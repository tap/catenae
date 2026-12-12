/// @file oscillator_support.h
/// @brief What the oscillator's batteries share: its controls' conversions as the requirements
/// state them, a run in calls, and the reference, the shape's path through a triangle two frames
/// wide, integrated from that definition in long double.
//
// Copyright 2026 Timothy Place
//
// The reference is written again from requirements/oscillator.sdoc and not from the stage: the
// phase's path is straight within a frame, a restart puts it at the design's phase, and each
// sample is the integral of the shape along that path weighted by a triangle two frames wide and
// of unit area. The integrals are exact on each piece of the path between two edges (Simpson's
// rule, the integrand a product of two straight lines). What it takes from the stage's
// arithmetic is what the requirements state in the format: a control's word, a restart's
// fraction and the part of the frame after it.

#ifndef CATENAE_TESTS_OSCILLATOR_SUPPORT_H
#define CATENAE_TESTS_OSCILLATOR_SUPPORT_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include "catenae/oscillator.h"
#include "catenae/phasor.h"
#include "catenae/span.h"

namespace oscillator_test {

    using catenae::oscillator_control;
    using catenae::oscillator_shape;

    constexpr long double k_cycle  = 4294967296.0L;
    constexpr long double k_two_pi = 6.28318530717958647692528676655900577L;

    /// A frequency control's increment (CAT-OSCILLATOR-006): c times 2^31, its fraction dropped,
    /// 2^31 - 1 at and above 1, -2^31 at and below -1, 0 for what is not a number.
    template <typename S>
    std::int32_t increment_of(S c) {
        if (std::isnan(c)) {
            return 0;
        }
        if (c >= S(1)) {
            return 0x7FFFFFFF;
        }
        if (c <= S(-1)) {
            return -0x7FFFFFFF - 1;
        }
        return static_cast<std::int32_t>(std::trunc(static_cast<long double>(c) * 2147483648.0L));
    }

    /// A sync control's word (CAT-OSCILLATOR-008): wrapped into [-1, 1), then times 2^31, its
    /// fraction dropped; -1 where it is not finite.
    template <typename S>
    std::int32_t phase_word_of(S c) {
        if (!std::isfinite(c)) {
            return -0x7FFFFFFF - 1;
        }
        const long double x = static_cast<long double>(c);
        const long double w = x - 2.0L * std::floor((x + 1.0L) * 0.5L);
        return static_cast<std::int32_t>(std::trunc(w * 2147483648.0L));
    }

    /// A sync control wrapped into [-1, 1) in the format, as the stage reads it, for the harness's
    /// check of a wild control; -1 where it is not finite, and 0 past the last odd integer.
    template <typename S>
    S wrapped_phase(S c) {
        constexpr S even = std::is_same<S, float>::value ? S(16777216.0) : S(9007199254740992.0);
        if (!std::isfinite(c)) {
            return S(-1);
        }
        if (c >= S(-1) && c < S(1)) {
            return c;
        }
        if (!(c > -even && c < even)) {
            return S(0);
        }
        const S w = c - S(2) * std::floor((c + S(1)) * S(0.5));
        return w >= S(1) || w < S(-1) ? S(-1) : w;
    }

    /// A frequency control as the stage reads it: clamped to [-1, 1], 0 for what is not a number.
    template <typename S>
    S clamped_frequency(S c) {
        return std::isnan(c) ? S(0) : (c > S(1) ? S(1) : (c < S(-1) ? S(-1) : c));
    }

    /// Whether a sync source's word rose through 0 the short way (CAT-OSCILLATOR-008).
    inline bool rose(std::int32_t before, std::int32_t now) {
        const auto step =
            static_cast<std::int32_t>(static_cast<std::uint32_t>(now) - static_cast<std::uint32_t>(before));
        return before < 0 && now >= 0 && step > 0;
    }

    /// A restart's fraction and the part of its frame's increment after it, in the format
    /// (CAT-OSCILLATOR-008): d = m / (m - m'), the part d times the increment's magnitude, its
    /// fraction dropped, at most that magnitude, with the increment's sign.
    template <typename S>
    struct restart_split {
        S            d;
        std::int32_t after;
    };

    template <typename S>
    restart_split<S> split(std::int32_t before, std::int32_t now, std::int32_t increment) {
        const auto step =
            static_cast<std::int32_t>(static_cast<std::uint32_t>(now) - static_cast<std::uint32_t>(before));
        const S             d = static_cast<S>(now) / static_cast<S>(step);
        const std::uint32_t whole =
            increment < 0 ? 0u - static_cast<std::uint32_t>(increment) : static_cast<std::uint32_t>(increment);
        const auto          made = static_cast<std::uint32_t>(d * static_cast<S>(whole));
        const std::uint32_t part = made > whole ? whole : made;
        return {d, static_cast<std::int32_t>(increment >= 0 ? part : 0u - part)};
    }

    /// A design as the stage realises it: its words and its amplitude.
    struct realised {
        oscillator_shape shape;
        std::uint32_t    word;  ///< the frequency's
        std::uint32_t    start; ///< the phase's
        std::uint32_t    width; ///< a pulse's
        long double      amplitude;
    };

    template <typename S>
    realised realised_of(const catenae::oscillator_design<S>& d) {
        return {d.shape, static_cast<std::uint32_t>(d.frequency * 4294967296.0),
                static_cast<std::uint32_t>(d.phase * 4294967296.0), static_cast<std::uint32_t>(d.width * 4294967296.0),
                static_cast<long double>(d.amplitude)};
    }

    /// The shape over a cycle as the requirements' table has it: a0 + s0 q before w, a1 +
    /// s1 (q - w) from it, q the phase in cycles on [0, 1).
    struct shape_rows {
        long double a0, s0, a1, s1, w;
    };

    inline shape_rows rows_of(const realised& r) {
        switch (r.shape) {
        case oscillator_shape::pulse:
            return {1.0L, 0.0L, -1.0L, 0.0L, static_cast<long double>(r.width) / k_cycle};
        case oscillator_shape::triangle:
            return {-1.0L, 4.0L, 1.0L, -4.0L, 0.5L};
        case oscillator_shape::saw:
        case oscillator_shape::sine: // no segments: the reference is a straight shape's
            break;
        }
        return {-1.0L, 2.0L, -1.0L, 2.0L, 1.0L};
    }

    /// The shape at phase p, in cycles, on the segment that holds phase `at` (a value on a
    /// segment's straight line, beyond its ends where p is).
    inline long double shape_at(const shape_rows& r, long double p, long double at) {
        const long double whole = std::floor(at);
        const long double q     = p - whole;
        return at - whole < r.w ? r.a0 + r.s0 * q : r.a1 + r.s1 * (q - r.w);
    }

    /// A straight piece of the phase's path: from time t0 to t1, from phase p0 to p1, in cycles.
    struct piece {
        long double t0, t1, p0, p1;
    };

    /// The path of one frame: one piece, or two about a restart.
    struct frame_path {
        piece parts[2];
        int   count;
    };

    /// The integral over a piece of the shape times a weight that is straight in time, w0 at
    /// t0 and w1 at t1, the piece cut at every edge it passes. With `extend`, the shape is the
    /// segment at the piece's end continued, with no edge (the frame before a reset).
    inline long double integral(const shape_rows& r, const piece& p, long double w0, long double w1, bool extend) {
        if (!(p.t1 > p.t0)) {
            return 0.0L;
        }
        const auto weight  = [&](long double t) { return w0 + (w1 - w0) * (t - p.t0) / (p.t1 - p.t0); };
        const auto phase   = [&](long double t) { return p.p0 + (p.p1 - p.p0) * (t - p.t0) / (p.t1 - p.t0); };
        const auto simpson = [&](long double ta, long double tb, long double at) {
            const long double tm = 0.5L * (ta + tb);
            return (tb - ta) / 6.0L
                   * (shape_at(r, phase(ta), at) * weight(ta) + 4.0L * shape_at(r, phase(tm), at) * weight(tm)
                      + shape_at(r, phase(tb), at) * weight(tb));
        };
        if (extend) {
            return simpson(p.t0, p.t1, p.p1);
        }
        // The edges strictly inside the piece, in the order the path meets them.
        long double       cuts[64];
        int               n  = 0;
        const bool        up = p.p1 > p.p0;
        const long double lo = up ? p.p0 : p.p1;
        const long double hi = up ? p.p1 : p.p0;
        for (long double k = std::floor(lo) - 1.0L; k <= std::floor(hi) + 1.0L && n < 62; k += 1.0L) {
            for (const long double b : {k, k + r.w}) {
                if (b > lo && b < hi) {
                    cuts[n++] = p.t0 + (b - p.p0) / (p.p1 - p.p0) * (p.t1 - p.t0);
                }
            }
        }
        for (int i = 1; i < n; ++i) { // in time
            for (int j = i; j > 0 && cuts[j] < cuts[j - 1]; --j) {
                const long double t = cuts[j];
                cuts[j]             = cuts[j - 1];
                cuts[j - 1]         = t;
            }
        }
        long double sum  = 0.0L;
        long double from = p.t0;
        for (int i = 0; i <= n; ++i) {
            const long double to = i < n ? cuts[i] : p.t1;
            if (to > from) {
                sum += simpson(from, to, phase(0.5L * (from + to)));
            }
            from = to;
        }
        return sum;
    }

    /// The controls a reference run is given: each frame's, where the type takes it.
    template <typename S>
    struct reference_controls {
        const S* frequency = nullptr; ///< a frequency control's values, or none
        const S* sync      = nullptr; ///< a sync source's phase, or none
    };

    /// The path of `frames` frames of a straight shape from reset, and its samples: the shape
    /// through the triangle, times the amplitude. The increment is the design's word, or with a
    /// frequency control each frame's conversion; a sync source restarts it as
    /// CAT-OSCILLATOR-008 says.
    template <typename S>
    std::vector<long double> reference(const catenae::oscillator_design<S>& design, std::size_t frames,
                                       reference_controls<S> controls, bool rest_of_control = false) {
        const realised          re = realised_of(design);
        const shape_rows        r  = rows_of(re);
        std::vector<frame_path> path(frames);
        std::uint32_t           u        = re.start;
        std::int32_t            m_before = 0;
        const std::int32_t      free_inc = static_cast<std::int32_t>(re.word);
        const std::int32_t      rest_inc =
            increment_of(static_cast<S>(static_cast<double>(free_inc) / 2147483648.0)); // CAT-OSCILLATOR-007
        std::int32_t inc = rest_of_control ? rest_inc : free_inc;
        for (std::size_t n = 0; n < frames; ++n) {
            if (controls.frequency != nullptr) {
                inc = increment_of(controls.frequency[n]);
            }
            const long double t         = static_cast<long double>(n);
            frame_path&       f         = path[n];
            bool              restarted = false;
            if (controls.sync != nullptr) {
                const std::int32_t m = phase_word_of(controls.sync[n]);
                if (rose(m_before, m)) {
                    const restart_split<S> s     = split<S>(m_before, m, inc);
                    const std::int32_t     first = static_cast<std::int32_t>(static_cast<std::uint32_t>(inc)
                                                                             - static_cast<std::uint32_t>(s.after));
                    const long double      at    = t + 1.0L - static_cast<long double>(s.d);
                    const long double      p0    = static_cast<long double>(u) / k_cycle;
                    const long double      q0    = static_cast<long double>(re.start) / k_cycle;
                    f.parts[0]                   = {t, at, p0, p0 + static_cast<long double>(first) / k_cycle};
                    f.parts[1]                   = {at, t + 1.0L, q0, q0 + static_cast<long double>(s.after) / k_cycle};
                    f.count                      = 2;
                    u                            = re.start + static_cast<std::uint32_t>(s.after);
                    restarted                    = true;
                }
                m_before = m;
            }
            if (!restarted) {
                const long double p0 = static_cast<long double>(u) / k_cycle;
                f.parts[0]           = {t, t + 1.0L, p0, p0 + static_cast<long double>(inc) / k_cycle};
                f.count              = 1;
                u += static_cast<std::uint32_t>(inc);
            }
        }
        std::vector<long double> y(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            const long double t   = static_cast<long double>(n);
            long double       sum = 0.0L;
            if (n == 0) { // the frame before a reset: the first segment continued, turning nothing
                const piece&      first = path[0].parts[0];
                const long double slope = first.p1 - first.p0;
                const long double end   = (first.t1 - first.t0) > 0.0L ? slope / (first.t1 - first.t0) : 0.0L;
                sum += integral(r, piece{-1.0L, 0.0L, first.p0 - end, first.p0}, 0.0L, 1.0L, true);
            }
            else {
                const frame_path& before = path[n - 1];
                for (int i = 0; i < before.count; ++i) {
                    const piece& p = before.parts[i];
                    sum += integral(r, p, p.t0 - (t - 1.0L), p.t1 - (t - 1.0L), false);
                }
            }
            const frame_path& here = path[n];
            for (int i = 0; i < here.count; ++i) {
                const piece& p = here.parts[i];
                sum += integral(r, p, t + 1.0L - p.t0, t + 1.0L - p.t1, false);
            }
            y[n] = sum * re.amplitude;
        }
        return y;
    }

    /// `frames` frames of a generator from reset, in calls of the sizes `sizes` repeats, with its
    /// controls' values: none, one or two arrays, each read from the frame the call starts at.
    template <typename G, typename... C>
    std::vector<typename G::value_type> run(const G& g, std::size_t frames, const std::vector<std::size_t>& sizes,
                                            const C*... controls) {
        using sample                   = typename G::value_type;
        constexpr std::size_t channels = G::output_port::values_per_frame;
        typename G::state     st;
        std::memset(&st, 0xA5, sizeof st);
        g.reset(st);
        std::vector<sample> out(frames * channels);
        std::size_t         done = 0;
        std::size_t         call = 0;
        while (done < frames) {
            const std::size_t n = sizes.empty() ? frames : std::min(sizes[call++ % sizes.size()], frames - done);
            g.generate(st, catenae::span<sample>(out.data() + done * channels, n * channels),
                       catenae::span<const sample>(controls + done, n)...);
            done += n;
        }
        return out;
    }

    /// The bits of a run: FNV-1a-64 over its sample words, one word a step (a pin).
    template <typename S>
    std::uint64_t fingerprint(const std::vector<S>& values) {
        using bits      = std::conditional_t<sizeof(S) == 8u, std::uint64_t, std::uint32_t>;
        std::uint64_t h = 0xCBF29CE484222325ull;
        for (const S v : values) {
            bits b = 0;
            std::memcpy(&b, &v, sizeof b);
            h ^= b;
            h *= 0x100000001B3ull;
        }
        return h;
    }

} // namespace oscillator_test

#endif // CATENAE_TESTS_OSCILLATOR_SUPPORT_H
