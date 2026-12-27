/// @file yin_sketch.h
/// Throwaway (docs/sketches/yin): the pitch detector docs/design/yin.md describes, whole, over the
/// library's public headers. Steps 1 to 5 of de Cheveigne and Kawahara's YIN (J. Acoust. Soc. Am.
/// 111(4), 2002): the difference function over a window that ends at the newest frame, its
/// cumulative mean normalized form d', the smallest lag that is a minimum of d' whose interpolated
/// depth is under a threshold, and that dip's place read from the difference function itself. The
/// last is read by Boersma's sin x / x in the lag domain (Proc. IFA 17, 1993, eq. 22) over 16 lags
/// where the paper fits a parabola. Step 6 is left out. `float` and `double`. It is no analyzer of
/// the library's and nothing is copied from it unread.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SKETCH_YIN_YIN_SKETCH_H
#define CATENAE_SKETCH_YIN_YIN_SKETCH_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/analyzer_traits.h"
#include "catenae/expected.h"
#include "catenae/made.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/with.h"

/// The floor under a dip's running sum, times this: 0 only to show what it is for (measure.py, `quiet`).
#ifndef YIN_FLOOR
#define YIN_FLOOR 1
#endif

/// 1 reads every dip's depth by the sinc too, the other answer to the design's first question: counted
/// (count.sh) and measured (measure.py, `sinc`).
#ifndef YIN_SINC_DEPTH
#define YIN_SINC_DEPTH 0
#endif

namespace sketch {

    using catenae::expected;
    using catenae::span;
    using catenae::status;

    /// A channel's pitch.
    template <typename S>
    struct yin_result {
        S period;       ///< frames of the detector's input; 0 for no pitch
        S aperiodicity; ///< the depth of the dip taken, or of the deepest when none is; 1 with no dip
    };

    /// What a detector is asked for. A frequency of 0 is as far as the type goes.
    template <typename S>
    struct yin_spec {
        S lowest    = S(0);   ///< the lowest pitch searched for, in cycles per sample
        S highest   = S(0);   ///< the highest
        S threshold = S(0.1); ///< the depth a dip must be under, the paper's

        constexpr yin_spec with_lowest(S value) const noexcept {
            return catenae::with(*this, &yin_spec::lowest, value);
        }

        constexpr yin_spec with_highest(S value) const noexcept {
            return catenae::with(*this, &yin_spec::highest, value);
        }

        constexpr yin_spec with_threshold(S value) const noexcept {
            return catenae::with(*this, &yin_spec::threshold, value);
        }
    };

    /// The lags searched and the threshold, of a detector whose longest period is `Longest`.
    template <typename S, std::size_t Longest>
    class yin_design {
      public:
        /// `invalid_argument` for a number below 0 or not a number, a threshold outside (0, 1), or a
        /// lowest pitch above the highest where both are given; `out_of_range` where the lags of the
        /// range are not 2 <= shortest < longest <= `Longest`. A period within four times the format's
        /// epsilon of a whole lag, relative, is that lag, so 1 / `Longest` is a lowest pitch the type has.
        static constexpr expected<yin_design, status> from_spec(const yin_spec<S>& spec) noexcept {
            if (!(spec.lowest >= S(0) && spec.highest >= S(0) && spec.threshold > S(0) && spec.threshold < S(1))) {
                return catenae::unexpected(status::invalid_argument);
            }
            if (spec.highest > S(0) && spec.lowest > spec.highest) {
                return catenae::unexpected(status::invalid_argument);
            }
            const S slack = S(4) * std::numeric_limits<S>::epsilon();
            const S most  = spec.lowest > S(0) ? S(1) / spec.lowest * (S(1) - slack) : S(Longest);
            const S least = spec.highest > S(0) ? S(1) / spec.highest * (S(1) + slack) : S(2);
            if (!(least >= S(2) && least < S(Longest) && most <= S(Longest) && most > S(2))) {
                return catenae::unexpected(status::out_of_range);
            }
            std::uint32_t longest = static_cast<std::uint32_t>(most);
            longest += S(longest) < most ? 1u : 0u;
            const std::uint32_t shortest = static_cast<std::uint32_t>(least);
            if (shortest >= longest) {
                return catenae::unexpected(status::out_of_range);
            }
            return yin_design(shortest, longest, spec.threshold);
        }

        constexpr std::uint32_t shortest() const noexcept {
            return m_shortest;
        }

        constexpr std::uint32_t longest() const noexcept {
            return m_longest;
        }

        constexpr S threshold() const noexcept {
            return m_threshold;
        }

      private:
        constexpr yin_design(std::uint32_t shortest, std::uint32_t longest, S threshold) noexcept
        : m_shortest{shortest}
        , m_longest{longest}
        , m_threshold{threshold} {}

        std::uint32_t m_shortest;
        std::uint32_t m_longest;
        S             m_threshold;
    };

    namespace sinc {

        constexpr std::size_t phases = 32; ///< reads a lag
        constexpr std::size_t side   = 8;  ///< whole lags each side of one

        /// sin(pi x), x on [0, 1], by its series: for constants alone.
        constexpr double sin_pi(double x) noexcept {
            const double t    = 3.14159265358979323846 * (x > 0.5 ? 1.0 - x : x);
            double       term = t;
            double       sum  = t;
            for (int n = 1; n < 12; ++n) {
                term *= -t * t / ((2.0 * n) * (2.0 * n + 1.0));
                sum += term;
            }
            return sum;
        }

        /// Equation 22's weight at `n` whole lags past the nearer one, itself `phi` away.
        constexpr double weight(double phi, std::size_t n) noexcept {
            const double u = phi + static_cast<double>(n);
            if (u == 0.0) {
                return 1.0;
            }
            const double s = sin_pi(phi) / (3.14159265358979323846 * u) * (n % 2 == 0 ? 1.0 : -1.0);
            const double c = sin_pi(u / (phi + static_cast<double>(side)) / 2.0); // 1/2 + 1/2 cos a = 1 - sin(a / 2)^2
            return s * (1.0 - c * c);
        }

        template <typename S>
        using table = std::array<std::array<S, 2 * side>, phases>;

        /// Row p reads at p / `phases` past a whole lag, from `side` - 1 lags before it to `side`
        /// after. Each row's weights are divided by their sum, at most 1.7e-4 from 1, so a constant reads
        /// as itself. That moves no accuracy that is measured here (measure.py, `read`); undivided, a read
        /// within a phase of a whole lag now and then stays on it.
        template <typename S>
        constexpr table<S> make() noexcept {
            table<S> t{};
            for (std::size_t p = 0; p < phases; ++p) {
                const double phi = static_cast<double>(p) / static_cast<double>(phases);
                double       sum = 0.0;
                for (std::size_t n = 0; n < side; ++n) {
                    sum += weight(phi, n) + weight(1.0 - phi, n);
                }
                for (std::size_t n = 0; n < side; ++n) {
                    t[p][side - 1 - n] = static_cast<S>(weight(phi, n) / sum);
                    t[p][side + n]     = static_cast<S>(weight(1.0 - phi, n) / sum);
                }
            }
            return t;
        }

        template <typename S>
        inline constexpr table<S> rows = make<S>();

    } // namespace sinc

    /// Each channel's period and aperiodicity over the last `Window` frames, every `Hop`: an analyzer.
    template <typename S, std::size_t Ch, std::size_t Longest, std::size_t Hop, std::size_t Window>
    class yin {
        static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value, "yin: float or double");
        static_assert(Hop >= 1 && Window % Hop == 0, "yin: a window is a whole number of hops");
        static_assert(Longest > 2 && Window >= Longest, "yin: a window is at least the longest period");

        static constexpr std::size_t k_hops = Window / Hop;
        static constexpr std::size_t k_lags = Longest + sinc::side + 1; ///< the last lag summed
        static constexpr std::size_t k_past = k_lags + 4;               ///< past frames kept: four are added at once

        using sums = std::array<S, k_lags + 1>; ///< by lag; at lag 0 the frames' own squares

        /// What rounding alone can put in d at a lag, by the window's energy and by its frames: 8
        /// epsilon of the input's rms, and squares lost to underflow. A running sum over k lags no
        /// greater than k of it holds no pitch: it is the last bits of a constant, or a decay.
        static constexpr S k_rounded =
            S(YIN_FLOOR) * S(64) * std::numeric_limits<S>::epsilon() * std::numeric_limits<S>::epsilon();
        static constexpr S k_lost = S(YIN_FLOOR) * S(128) * std::numeric_limits<S>::min() * S(Window);

      public:
        using input_port                           = catenae::port<S, Ch>;
        using result_type                          = std::array<yin_result<S>, Ch>;
        using design_type                          = yin_design<S, Longest>;
        static constexpr std::size_t hop_frames    = Hop;
        static constexpr std::size_t window_frames = Window;
        static constexpr bool        rests_at_zero = true;

        struct state {
            std::array<std::array<S, 2 * k_past>, Ch> past;    ///< newest first from `at`, twice
            std::array<std::array<sums, Ch>, k_hops>  hops;    ///< the window's hops
            std::array<sums, Ch>                      running; ///< the hop so far
            sums                                      curve;   ///< a hop's end's difference function
            result_type                               latest;  ///< the latest result
            std::uint32_t                             at;      ///< where the newest past frame is
            std::uint32_t                             frames;  ///< frames into the hop
            std::uint32_t                             slot;    ///< where the next hop's sums go
            std::uint32_t                             ready;   ///< results since reset, wrapping
        };

        explicit constexpr yin(const design_type& design) noexcept
        : m_design{design} {}

        static constexpr expected<yin, status> from_spec(const yin_spec<S>& spec) noexcept {
            return catenae::made<yin>(design_type::from_spec(spec));
        }

        constexpr const design_type& design() const noexcept {
            return m_design;
        }

        constexpr void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        void analyze(state& st, span<const S> in) const noexcept {
            const std::size_t frames = in.size() / Ch;
            std::size_t       done   = 0;
            while (done < frames) {
                const std::size_t left = frames - done;
                const std::size_t room = Hop - st.frames;
                const std::size_t n    = left >= 4 && room >= 4 ? 4 : 1;
                st.at                  = static_cast<std::uint32_t>(st.at >= n ? st.at - n : st.at + k_past - n);
                for (std::size_t c = 0; c < Ch; ++c) {
                    S* const past = st.past[c].data();
                    for (std::size_t i = 0; i < n; ++i) { // the newest at `at`
                        const std::size_t a = st.at + (n - 1 - i);
                        const std::size_t b = a < k_past ? a : a - k_past;
                        past[b]             = in[(done + i) * Ch + c];
                        past[b + k_past]    = past[b];
                    }
                    if (n == 4) {
                        add_four(st.running[c].data(), past + st.at);
                    }
                    else {
                        add_one(st.running[c].data(), past + st.at);
                    }
                }
                done += n;
                st.frames += static_cast<std::uint32_t>(n);
                if (st.frames == Hop) {
                    close_hop(st);
                }
            }
        }

        const result_type& result(const state& st) const noexcept {
            return st.latest;
        }

        std::uint32_t results_ready(const state& st) const noexcept {
            return st.ready;
        }

      private:
        /// Equation 6's term of the newest frame, `x[0]`, at every lag.
        static void add_one(S* CATENAE_RESTRICT r, const S* CATENAE_RESTRICT x) noexcept {
            const S v = x[0];
            r[0] += v * v;
            for (std::size_t k = 1; k <= k_lags; ++k) {
                const S d = v - x[k];
                r[k] += d * d;
            }
        }

        /// The terms of the newest four frames, in their order: `add_one`'s bits, one pass.
        static void add_four(S* CATENAE_RESTRICT r, const S* CATENAE_RESTRICT x) noexcept {
            const S v0 = x[3];
            const S v1 = x[2];
            const S v2 = x[1];
            const S v3 = x[0];
            r[0] += v0 * v0;
            r[0] += v1 * v1;
            r[0] += v2 * v2;
            r[0] += v3 * v3;
            for (std::size_t k = 1; k <= k_lags; ++k) {
                const S d0  = v0 - x[k + 3];
                const S d1  = v1 - x[k + 2];
                const S d2  = v2 - x[k + 1];
                const S d3  = v3 - x[k];
                S       sum = r[k];
                sum += d0 * d0;
                sum += d1 * d1;
                sum += d2 * d2;
                sum += d3 * d3;
                r[k] = sum;
            }
        }

        /// The vertex of the parabola through a, b, c at -1, 0, 1, held within half a step: its
        /// place, and its depth in `depth`.
        static S vertex(S a, S b, S c, S& depth) noexcept {
            const S bend = a - S(2) * b + c;
            depth        = b;
            if (!(bend > S(0))) {
                return S(0);
            }
            S place = (a - c) / (S(2) * bend);
            place   = place > S(0.5) ? S(0.5) : (place < S(-0.5) ? S(-0.5) : place);
            depth   = b - (a - c) * place / S(4);
            return place;
        }

        /// The difference function at `q` / `sinc::phases` lags; a lag below 0 reads its mirror.
        static S read(const S* d, std::uint32_t q) noexcept {
            const std::size_t                    whole = q / sinc::phases;
            const std::array<S, 2 * sinc::side>& w     = sinc::rows<S>[q % sinc::phases];
            S                                    sum   = S(0);
            for (std::size_t n = 0; n < w.size(); ++n) {
                const std::size_t k = whole + n;
                sum += w[n] * d[k >= sinc::side - 1 ? k - (sinc::side - 1) : sinc::side - 1 - k];
            }
            return sum;
        }

        void close_hop(state& st) const noexcept {
            st.hops[st.slot] = st.running;
            st.running       = {};
            st.slot          = st.slot + 1 == k_hops ? 0 : st.slot + 1;
            st.frames        = 0;
            ++st.ready;
            for (std::size_t c = 0; c < Ch; ++c) {
                S* CATENAE_RESTRICT d = st.curve.data();
                st.curve              = st.hops[st.slot][c]; // oldest first
                for (std::size_t h = 1; h < k_hops; ++h) {
                    const std::size_t i = st.slot + h < k_hops ? st.slot + h : st.slot + h - k_hops;
                    const S* const    s = st.hops[i][c].data();
                    for (std::size_t k = 0; k <= k_lags; ++k) {
                        d[k] += s[k];
                    }
                }
                const S energy = d[0];
                d[0]           = S(0); // d's own value there
                st.latest[c]   = search(d, energy * k_rounded + k_lost);
            }
        }

        /// Steps 3 to 5 over a window's difference function, in which rounding can leave `floor` a lag.
        /// The dip step 4 takes is a pitch only where its own running sum is above that: a longer one is
        /// not looked for, since it would be a multiple of the first.
        yin_result<S> search(const S* d, S floor) const noexcept {
            S total = S(0);
            for (std::size_t k = 1; k <= k_lags; ++k) {
                total += d[k];
            }
            if (!(total > floor * S(k_lags) && total <= std::numeric_limits<S>::max())) {
                return {S(0), S(1)}; // silence, a constant, or sums that are not finite
            }
            S sum   = d[1];
            S two   = S(1); // d' two lags back, and one: d'(1) is 1
            S one   = S(1);
            S least = S(1);
            for (std::uint32_t k = 2; k <= m_design.longest() + 1; ++k) {
                sum += d[k];
                const S             now = sum > S(0) ? d[k] / sum * S(k) : S(1);
                const std::uint32_t dip = k - 1;
                if (one <= two && one < now && one < S(1) && dip >= m_design.shortest()) {
                    S depth;
#if YIN_SINC_DEPTH
                    std::uint32_t at = dip;
                    S             to = sum - d[k];
                    while (at < m_design.longest() && d[at + 1] < d[at]) {
                        ++at;
                        to += d[at];
                    }
                    const S period = place(d, at, depth);
                    depth          = depth > S(0) ? depth / to * S(at) : S(0);
                    if (depth < m_design.threshold()) {
                        return sum > floor * S(k) ? yin_result<S>{period, depth} : yin_result<S>{S(0), S(1)};
                    }
#else
                    static_cast<void>(vertex(two, one, now, depth));
                    depth = depth > S(0) ? depth : S(0);
                    if (depth < m_design.threshold()) {
                        if (!(sum > floor * S(k))) {
                            return {S(0), S(1)};
                        }
                        S unused;
                        return {place(d, dip, unused), depth};
                    }
#endif
                    least = depth < least ? depth : least;
                }
                two = one;
                one = now;
            }
            return {S(0), least};
        }

        /// Where the difference function is least by the dip of d' at `dip`: its own minimum is there
        /// or later, d' being pulled toward shorter lags by the mean it is divided by. The walk stops at
        /// the design's longest lag, and the reads go less than a lag past it. `depth` is d's value there.
        S place(const S* d, std::uint32_t dip, S& depth) const noexcept {
            while (dip < m_design.longest() && d[dip + 1] < d[dip]) {
                ++dip;
            }
            constexpr auto phases = static_cast<std::uint32_t>(sinc::phases);
            std::uint32_t  q      = dip * phases;
            S              least  = d[dip];
            for (std::uint32_t step = phases / 2; step > 0; step /= 2) {
                const std::uint32_t before = q - step;
                const std::uint32_t after  = q + step;
                const S             a      = read(d, before);
                const S             b      = read(d, after);
                if (a < least) {
                    q     = before;
                    least = a;
                }
                if (b < least) {
                    q     = after;
                    least = b;
                }
            }
            return (S(q) + vertex(read(d, q - 1), least, read(d, q + 1), depth)) / S(phases);
        }

        design_type m_design;
    };

} // namespace sketch


namespace catenae {

    template <typename S, std::size_t Ch, std::size_t Longest, std::size_t Hop, std::size_t Window>
    struct is_analyzer<sketch::yin<S, Ch, Longest, Hop, Window>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_SKETCH_YIN_YIN_SKETCH_H
