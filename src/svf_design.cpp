/// @file svf_design.cpp
/// @brief The state-variable filter's designer, in float and in double: the rows of a spec, and
/// the latency, the tails and the residue of the words a stage holds.
//
// Copyright 2026 Timothy Place
//
// The filter and its mixes are Simper's ("Solving the continuous SVF equations using trapezoidal
// integration and equivalent currents", Cytomic, 2013), the Butterworth Qs Oppenheim and
// Schafer's ("Discrete-Time Signal Processing", 3rd ed., 7.2). How a resonance is spread over two
// or four sections and the morph's walk are TapTools' choices, carried as ideas (NOTICE.md).
//
// Everything is in the type R the stage's words are in, each constant written in R: the float
// designer calls `tan`, `atan`, `exp`, `sqrt`, `log` and `log1p` in single precision and nothing
// else of the maths library, so an image that links it links no software double. It scans no grid
// of a thousand points and searches nothing: the latency's points are under a hundred and fifty,
// each evaluated as it is met and none kept, and the tails are a recurrence of at most 64 passes. A
// controlled design repeats a design's work at each of its range's points, fewer than three hundred,
// each made as it is met and only the largest of each number kept.

#include "catenae/svf_design.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/compiler.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae/svf_controlled_design.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        template <typename R>
        constexpr R k_svf_pi = static_cast<R>(3.141592653589793238462643383279502884);
        template <typename R>
        constexpr R k_root_two = static_cast<R>(1.4142135623730951);
        template <typename R>
        constexpr R k_ln10_over_40 = static_cast<R>(0.057564627324851146);
        template <typename R>
        constexpr R k_half_ln_two = static_cast<R>(0.34657359027997264);

        /// 120 dB, in nepers: the practical tail's span.
        template <typename R>
        constexpr R k_practical_nepers = static_cast<R>(13.815510557964274);

        /// The logarithm of R's largest finite value over its smallest normal one.
        template <typename R>
        constexpr R k_range_nepers = std::numeric_limits<R>::digits == 24 ? static_cast<R>(176.05938380262145)
                                                                          : static_cast<R>(1418.1791314256482);

        /// The most a frame may be taken to remove of a pole's margin, 1 - 2^-20: the deadbeat
        /// row, both poles at 0, then decays 13.9 nepers a frame and not without bound.
        template <typename R>
        constexpr R k_margin_cap = static_cast<R>(0.9999990463256836);

        /// The condition past which a section's eigenvectors are taken as coincident.
        template <typename R>
        constexpr R k_kappa_cap = static_cast<R>(1e6);

        /// The Butterworth Qs of order 4 and of order 8, sharpest last.
        template <typename R>
        constexpr std::array<R, 2> k_q_of_two = {static_cast<R>(0.54119610014619698),
                                                 static_cast<R>(1.30656296487637653)};
        template <typename R>
        constexpr std::array<R, 4> k_q_of_four = {
            static_cast<R>(0.50979557910415917), static_cast<R>(0.60134488693504529),
            static_cast<R>(0.89997622313641570), static_cast<R>(2.56291544774150618)};

        /// The eight points of an octave, 2^(j/8).
        template <typename R>
        constexpr std::array<R, 8> k_octave = {static_cast<R>(1.0),
                                               static_cast<R>(1.0905077326652577),
                                               static_cast<R>(1.189207115002721),
                                               static_cast<R>(1.2968395546510096),
                                               static_cast<R>(1.4142135623730951),
                                               static_cast<R>(1.5422108254079407),
                                               static_cast<R>(1.681792830507429),
                                               static_cast<R>(1.8340080864093424)};

        /// 2^-4 to 2^4.
        template <typename R>
        constexpr std::array<R, 9> k_octaves = {static_cast<R>(0.0625), static_cast<R>(0.125), static_cast<R>(0.25),
                                                static_cast<R>(0.5),    static_cast<R>(1.0),   static_cast<R>(2.0),
                                                static_cast<R>(4.0),    static_cast<R>(8.0),   static_cast<R>(16.0)};

        /// The grid's finite points above 0: four octaves each side of the corner, eight an octave.
        constexpr std::size_t k_grid_points = 65;

        /// How far from its centre each point about a corner is, in halves of its width.
        template <typename R>
        constexpr std::array<R, 9> k_skirt = {static_cast<R>(-1.0),   static_cast<R>(-0.5), static_cast<R>(-0.25),
                                              static_cast<R>(-0.125), static_cast<R>(0.0),  static_cast<R>(0.125),
                                              static_cast<R>(0.25),   static_cast<R>(0.5),  static_cast<R>(1.0)};

        /// The points a section's row knows about itself: nine about its corner, two at its
        /// gain's peak, nine about its numerator's corner.
        constexpr std::size_t k_known_points = 20;

        /// The bisections that find an edge of the band.
        constexpr int k_edge_bisections = 24;

        /// The passes the tail's recurrence may take.
        constexpr int k_tail_passes = 64;

        template <typename R>
        constexpr R magnitude(R x) noexcept {
            return x < R{0} ? -x : x;
        }

        template <typename R>
        constexpr R smaller(R a, R b) noexcept {
            return b < a ? b : a;
        }

        template <typename R>
        constexpr R larger(R a, R b) noexcept {
            return a < b ? b : a;
        }

        /// Whether the response reads its gain, which only one section can have.
        constexpr bool has_gain(svf_response r) noexcept {
            return r == svf_response::bell || r == svf_response::low_shelf || r == svf_response::high_shelf;
        }

        /// Whether the deviation is read at every point: a response with no stopband.
        constexpr bool passes_everywhere(svf_response r) noexcept {
            return r == svf_response::allpass || has_gain(r);
        }

        /// g = tan(pi f), by its reciprocal above a quarter of the rate, so the argument of `tan`
        /// is never near its pole.
        template <typename R>
        R g_of(R f) noexcept {
            if (f <= static_cast<R>(0.25)) {
                return std::tan(k_svf_pi<R> * f);
            }
            return R{1} / std::tan(k_svf_pi<R> * (static_cast<R>(0.5) - f));
        }

        /// A section's row from the corner's `g`, its `k` and the gain's A and its root.
        template <typename R>
        svf_row<R> row_of(const svf_request<R>& request, R g, R k, R a, R root_a) noexcept {
            constexpr R zero{0};
            constexpr R one{1};
            constexpr R two{2};
            switch (request.response) {
            case svf_response::lowpass:
                return {g, k, zero, zero, one};
            case svf_response::highpass:
                return {g, k, one, -k, -one};
            case svf_response::bandpass:
                return {g, k, zero, one, zero};
            case svf_response::notch:
                return {g, k, one, -k, zero};
            case svf_response::allpass:
                return {g, k, one, -two * k, zero};
            case svf_response::peak:
                return {g, k, one, -k, -two};
            case svf_response::bell: {
                const R kb = k / a;
                return {g, kb, one, kb * (a * a - one), zero};
            }
            case svf_response::low_shelf:
                return {g / root_a, k, one, k * (a - one), a * a - one};
            case svf_response::high_shelf: {
                const R m0 = a * a;
                return {g * root_a, k, m0, k * (one - a) * a, one - m0};
            }
            case svf_response::morph:
                break;
            }
            // The morph: five stops a quarter apart, and between two neighbours their blend.
            const std::array<std::array<R, 3>, 5> stop = {
                {{zero, zero, one}, {zero, one, zero}, {one, -k, -one}, {one, -k, zero}, {zero, zero, one}}};
            const R           p = request.position * static_cast<R>(4);
            const std::size_t i =
                p < R{1} ? std::size_t{0} : (p < R{2} ? std::size_t{1} : (p < R{3} ? std::size_t{2} : std::size_t{3}));
            const R t = p - static_cast<R>(i);
            return {g, k, stop[i][0] + t * (stop[i + 1][0] - stop[i][0]),
                    stop[i][1] + t * (stop[i + 1][1] - stop[i][1]), stop[i][2] + t * (stop[i + 1][2] - stop[i][2])};
        }

        // --- Latency: the group delay as a rational function of x = tan(pi f) / g --------------
        //
        // The functions marked CATENAE_NOINLINE here and below are kept out of line for their
        // callers' frames: where double is computed in software (the Cortex-M33) or instrumented
        // (TSan on arm64), their copies inlined took a caller past the 512 bytes a frame may take.

        /// A section's numerator, n2 s^2 + n1 s + n0, over s^2 + k s + 1.
        template <typename R>
        struct numerator {
            R n2;
            R n1;
            R n0;
        };

        template <typename R>
        numerator<R> numerator_of(const svf_row<R>& row) noexcept {
            return {row[2], row[2] * row[1] + row[3], row[2] + row[4]};
        }

        /// The cascade's power gain at x, and at Nyquist, where x is without bound.
        template <typename R>
        CATENAE_NOINLINE R power_gain(span<const svf_row<R>> rows, R x) noexcept {
            const R xx  = x * x;
            const R u   = (R{1} - x) * (R{1} + x); // 1 - x^2, with no cancellation beside the corner
            R       out = R{1};
            for (const svf_row<R>& row : rows) {
                const numerator<R> n  = numerator_of(row);
                const R            re = n.n0 - n.n2 * xx;
                out *= (re * re + n.n1 * n.n1 * xx) / (u * u + row[1] * row[1] * xx);
            }
            return out;
        }

        template <typename R>
        R power_gain_at_nyquist(span<const svf_row<R>> rows) noexcept {
            R out = R{1};
            for (const svf_row<R>& row : rows) {
                out *= row[2] * row[2];
            }
            return out;
        }

        /// The cascade's group delay at x, in frames: each section's denominator's less its
        /// numerator's (none where the numerator is a constant or a pure power of s), times the
        /// bilinear map's dx / d omega.
        template <typename R>
        CATENAE_NOINLINE R group_delay(span<const svf_row<R>> rows, R x) noexcept {
            const R xx  = x * x;
            const R u   = (R{1} - x) * (R{1} + x);
            R       sum = R{0};
            for (const svf_row<R>& row : rows) {
                const R            g    = row[0];
                const R            k    = row[1];
                const numerator<R> n    = numerator_of(row);
                const R            re   = n.n0 - n.n2 * xx;
                const R            mag  = re * re + n.n1 * n.n1 * xx;
                const R            den  = k * (R{1} + xx) / (u * u + k * k * xx);
                const R            num  = mag > R{0} ? n.n1 * (n.n0 + n.n2 * xx) / mag : R{0};
                const R            warp = (R{1} + g * g * xx) / (R{2} * g);
                sum += (den - num) * warp;
            }
            return sum;
        }

        template <typename R>
        R group_delay_at_nyquist(span<const svf_row<R>> rows) noexcept {
            R sum = R{0};
            for (const svf_row<R>& row : rows) {
                const numerator<R> n   = numerator_of(row);
                R                  num = R{0};
                if (magnitude(n.n2) > R{0}) {
                    num = n.n1 / n.n2;
                }
                else if (magnitude(n.n1) > R{0}) {
                    num = n.n0 / n.n1;
                }
                sum += (row[1] - num) * row[0] / R{2};
            }
            return sum;
        }

        /// What a row knows of where its delay turns: the half-width of its corner, its gain's
        /// peak (0 where it has none), its numerator's corner (0 where it has none) and that
        /// corner's half-width.
        template <typename R>
        struct landmarks {
            R width;
            R peak;
            R zero;
            R zero_width;
        };

        template <typename R>
        landmarks<R> landmarks_of(const svf_row<R>& row) noexcept {
            const R            k = row[1];
            const numerator<R> n = numerator_of(row);
            landmarks<R>       m = {smaller(k, R{1}), R{0}, R{0}, R{0}};
            if (k * k < R{2}) {
                m.peak = std::sqrt(R{1} - k * k / R{2});
            }
            if (n.n0 * n.n2 > R{0}) {
                m.zero       = std::sqrt(n.n0 / n.n2);
                m.zero_width = smaller(magnitude(n.n1) / std::sqrt(n.n0 * n.n2), R{1});
            }
            return m;
        }

        /// The j-th of a row's known points, in three ascending runs (0 to 8, 9 and 10, 11 to 19);
        /// not above 0 where the row has no such point.
        template <typename R>
        R known_point(const landmarks<R>& m, std::size_t j) noexcept {
            if (j < 9) {
                return R{1} + k_skirt<R>[j] * m.width;
            }
            if (j < 11) {
                if (!(m.peak > R{0})) {
                    return R{0};
                }
                return j == 9 ? m.peak : R{1} / m.peak;
            }
            return m.zero * (R{1} + k_skirt<R>[j - 11] * m.zero_width);
        }

        /// The i-th finite point of the grid above 0: 2^((i - 32) / 8).
        template <typename R>
        R grid_point(std::size_t i) noexcept {
            return k_octave<R>[i % 8] * k_octaves<R>[i / 8];
        }

        /// Where a response's nominal latency is read.
        enum class reference : std::uint8_t { dc, corner, nyquist };

        template <typename R>
        reference reference_of(const svf_request<R>& request) noexcept {
            if (request.response == svf_response::highpass) {
                return reference::nyquist;
            }
            if (request.response == svf_response::bandpass
                || (request.response == svf_response::morph && request.position <= static_cast<R>(0.5))) {
                return reference::corner;
            }
            return reference::dc;
        }

        /// The largest power gain over the grid, the rows' known points and Nyquist.
        template <typename R>
        CATENAE_NOINLINE R largest_gain(span<const svf_row<R>> rows) noexcept {
            R most = larger(power_gain(rows, R{0}), power_gain_at_nyquist(rows));
            for (std::size_t i = 0; i < k_grid_points; ++i) {
                most = larger(most, power_gain(rows, grid_point<R>(i)));
            }
            for (const svf_row<R>& row : rows) {
                const landmarks<R> m = landmarks_of(row);
                for (std::size_t j = 0; j < k_known_points; ++j) {
                    const R x = known_point(m, j);
                    if (x > R{0}) {
                        most = larger(most, power_gain(rows, x));
                    }
                }
            }
            return most;
        }

        /// The points in ascending order, each met once and none kept: the grid and, for each
        /// section, its three runs of known points, merged by their heads.
        template <typename R>
        class point_walk {
          public:
            explicit point_walk(span<const svf_row<R>> rows) noexcept
            : m_sections(rows.size()) {
                for (std::size_t s = 0; s < m_sections; ++s) {
                    m_marks[s] = landmarks_of(rows[s]);
                }
                for (std::size_t source = 0; source < 1 + 3 * m_sections; ++source) {
                    m_next[source] = 0;
                    settle(source);
                }
            }

            /// The next point into `x`, or false when there are no more.
            bool next(R& x) noexcept {
                std::size_t from = k_none;
                R           low  = std::numeric_limits<R>::max();
                for (std::size_t source = 0; source < 1 + 3 * m_sections; ++source) {
                    if (m_head[source] < low) {
                        low  = m_head[source];
                        from = source;
                    }
                }
                if (from == k_none) {
                    return false;
                }
                x = low;
                ++m_next[from];
                settle(from);
                return true;
            }

          private:
            static constexpr std::size_t k_none    = 13;
            static constexpr std::size_t k_sources = 13; // the grid, and three runs a section

            /// How many points a source has, and its i-th.
            static std::size_t count_of(std::size_t source) noexcept {
                if (source == 0) {
                    return k_grid_points;
                }
                return (source - 1) % 3 == 1 ? std::size_t{2} : std::size_t{9};
            }

            R point_of(std::size_t source, std::size_t i) const noexcept {
                if (source == 0) {
                    return grid_point<R>(i);
                }
                const std::size_t run   = (source - 1) % 3;
                const std::size_t first = run == 0 ? std::size_t{0} : (run == 1 ? std::size_t{9} : std::size_t{11});
                return known_point(m_marks[(source - 1) / 3], first + i);
            }

            /// The source's head at its cursor, past any point not above 0; R's largest when the
            /// source has no more.
            void settle(std::size_t source) noexcept {
                m_head[source] = std::numeric_limits<R>::max();
                while (m_next[source] < count_of(source)) {
                    const R x = point_of(source, m_next[source]);
                    if (x > R{0}) {
                        m_head[source] = x;
                        return;
                    }
                    ++m_next[source];
                }
            }

            std::size_t                         m_sections;
            std::array<landmarks<R>, 4>         m_marks{};
            std::array<R, k_sources>            m_head{};
            std::array<std::uint8_t, k_sources> m_next{};
        };

        /// The edge of the band between `inside`, whose power gain is at least `floor`, and
        /// `outside`, whose is not, found by bisecting their geometric mean.
        template <typename R>
        R edge_of(span<const svf_row<R>> rows, R inside, R outside, R floor) noexcept {
            for (int pass = 0; pass < k_edge_bisections; ++pass) {
                const R mid = std::sqrt(inside * outside);
                if (power_gain(rows, mid) >= floor) {
                    inside = mid;
                }
                else {
                    outside = mid;
                }
            }
            return inside;
        }

        /// `worst` raised to the largest departure of the group delay from `nominal` over the
        /// walk's points that are in the band, `all` or at least `floor`, an edge of the band
        /// found between two neighbours one of which is in it. The walk is the caller's, so that
        /// no one frame holds both it and the loop.
        template <typename R>
        CATENAE_NOINLINE R deviation_over_walk(span<const svf_row<R>> rows, point_walk<R>& walk, R nominal, R floor,
                                               bool all, R worst) noexcept {
            R    x        = R{0};
            R    before   = R{0};
            bool was_in   = false;
            bool any_seen = false;
            while (walk.next(x)) {
                const bool in = all || power_gain(rows, x) >= floor;
                if (in) {
                    worst = larger(worst, magnitude(group_delay(rows, x) - nominal));
                }
                if (any_seen && in != was_in) {
                    const R edge = edge_of(rows, in ? x : before, in ? before : x, floor);
                    worst        = larger(worst, magnitude(group_delay(rows, edge) - nominal));
                }
                before   = x;
                was_in   = in;
                any_seen = true;
            }
            return worst;
        }

        /// `{nominal, deviation}` in frames: the group delay at the response's reference, and
        /// its largest departure over the points that are in the band, at 0, along the walk and
        /// at Nyquist.
        template <typename R>
        CATENAE_NOINLINE stage_latency latency_of(const svf_request<R>& request, span<const svf_row<R>> rows) noexcept {
            const reference at      = reference_of(request);
            const R         nominal = at == reference::nyquist ? group_delay_at_nyquist(rows)
                                                               : group_delay(rows, at == reference::corner ? R{1} : R{0});
            const bool all = passes_everywhere(request.response);
            // Half power less a sixty-fourth: at half power exactly a Butterworth's cutoff is a
            // tie, which a float design and a double one would break differently.
            const R floor = all ? R{0} : static_cast<R>(0.4921875) * largest_gain(rows);
            R       worst = R{0};
            if (all || power_gain(rows, R{0}) >= floor) {
                worst = magnitude(group_delay(rows, R{0}) - nominal);
            }
            point_walk<R> walk(rows);
            worst = deviation_over_walk(rows, walk, nominal, floor, all, worst);
            if (all || power_gain_at_nyquist(rows) >= floor) {
                worst = larger(worst, magnitude(group_delay_at_nyquist(rows) - nominal));
            }
            return {static_cast<float>(nominal), static_cast<float>(worst)};
        }

        // --- Tails: from the words a stage holds ------------------------------------------------

        /// What the tails and the residue take from a section's words.
        template <typename R>
        struct section_numbers {
            R decay; ///< nepers a frame, of the slower pole
            R rho;   ///< exp(-decay)
            R away;  ///< 1 - rho, with no subtraction
            R kappa; ///< the condition of the transition's eigenvectors
            R b;     ///< what a frame of input adds to the states, its norm
            R c;     ///< what the states give the output, its norm
            R d;     ///< what the input gives the output
        };

        /// Those numbers for words that are damped, whose `1 - a1 - g a2` is `h`, exactly as the
        /// words hold it. With q = g a2 the transition's trace is 2 (a1 - q) and its determinant
        /// 1 - 2 h, so its poles are a1 - q +- sqrt(h^2 - 4 a1 q): complex where that is negative,
        /// of radius sqrt(1 - 2 h); else real, 1 less the upper being 2 q (1 + 2 a1 / (h + r)) and
        /// 1 plus the lower 2 a1 (1 + 2 q / (h + r)), each a sum of positive terms. Nothing here
        /// subtracts nearly equal numbers, and nothing passes through a pole radius.
        template <typename R>
        CATENAE_NOINLINE section_numbers<R> numbers_of(const svf_row<R>& row, const svf_pair<R>& derived,
                                                       R h) noexcept {
            const R g    = row[0];
            const R k    = row[1];
            const R a1   = derived[0];
            const R a2   = derived[1];
            const R q    = g * a2;
            const R disc = h * h - static_cast<R>(4) * a1 * q;
            R       away = R{0};
            R       decay{};
            if (disc < R{0}) {
                const R taken = smaller(R{2} * h, k_margin_cap<R>);
                decay         = -std::log1p(-taken) / R{2};
                away          = taken / (R{1} + std::sqrt(R{1} - taken));
            }
            else {
                const R r      = std::sqrt(disc);
                const R margin = R{2} * smaller(q * (R{1} + R{2} * a1 / (h + r)), a1 * (R{1} + R{2} * q / (h + r)));
                away           = smaller(margin, k_margin_cap<R>);
                decay          = -std::log1p(-away);
            }
            const R gap   = magnitude(R{2} - k);
            const R kappa = gap > static_cast<R>(1e-6) ? std::sqrt((R{2} + k) / gap) : k_kappa_cap<R>;
            const R ga2   = g * a2;
            const R c1    = row[3] * a1 + row[4] * g * a1;
            const R c2    = -row[3] * a2 + row[4] * (R{1} - ga2);
            return {decay,
                    std::exp(-decay),
                    away,
                    kappa,
                    R{2} * a2 * std::sqrt(R{1} + g * g),
                    std::sqrt(c1 * c1 + c2 * c2),
                    magnitude(row[2] + row[3] * a2 + row[4] * ga2)};
        }

        /// The logarithm of the most the cascade's states can be, in units of the slowest
        /// section's decay over n frames, from a start of norm 1: each section's own, and what
        /// the sections before it feed it.
        template <typename R>
        R growth(span<const section_numbers<R>> sections, R n) noexcept {
            R drive  = R{0};
            R radius = R{0};
            R worst  = R{0};
            for (const section_numbers<R>& s : sections) {
                const R kap  = smaller(s.kappa, (R{1} + k_root_two<R> * n) / s.rho);
                const R top  = larger(s.rho, radius);
                const R gap  = magnitude(s.rho - radius);
                const R conv = (gap * n <= top ? n : top / gap) / top;
                const R mine = kap * (R{1} + s.b * drive * conv);
                drive        = s.c * mine + s.d * drive;
                radius       = top;
                worst        = larger(worst, mine);
            }
            return std::log(worst);
        }

        /// The frames in which every state falls by exp(-nepers), a bound: a recurrence from the
        /// slowest decay alone, a part in 1,024 more and two frames a section, which are the
        /// deadbeat design's; `size_t`'s largest where it does not fit.
        template <typename R>
        std::size_t tail_for(span<const section_numbers<R>> sections, R nepers) noexcept {
            R slowest = sections[0].decay;
            for (const section_numbers<R>& s : sections) {
                slowest = smaller(slowest, s.decay);
            }
            const R need = nepers + k_half_ln_two<R>;
            R       n    = need / slowest;
            for (int pass = 0; pass < k_tail_passes; ++pass) {
                const R    after   = (need + growth(sections, n)) / slowest;
                const bool settled = after - n < static_cast<R>(0.5);
                n                  = after;
                if (settled) {
                    break;
                }
            }
            const R           scaled = n * static_cast<R>(1.0009765625);
            const std::size_t most   = std::numeric_limits<std::size_t>::max();
            if (!(scaled < static_cast<R>(most - 16))) {
                return most;
            }
            auto whole = static_cast<std::size_t>(scaled);
            if (static_cast<R>(whole) < scaled) {
                ++whole;
            }
            return whole + 2 * sections.size();
        }

        /// One section's numbers, into `n`, and what its output can be held at under flush-to-zero,
        /// in units of the smallest normal value, from what its input can be, `feed`; `least` takes
        /// the least of the sections' levels. Out of line, so that the caller's frame holds the
        /// sections' numbers and not this arithmetic as well.
        template <typename R>
        CATENAE_NOINLINE R section_held(const svf_row<R>& row, const svf_pair<R>& derived, section_numbers<R>& n,
                                        R feed, R& least) noexcept {
            n             = numbers_of(row, derived, svf_half_damping(row[0], derived[0], derived[1]));
            const R g     = row[0];
            const R total = smaller(n.kappa / n.away, R{1} / (n.rho * n.away) + k_root_two<R> / (n.away * n.away));
            const R ic2   = static_cast<R>(6) * g + static_cast<R>(5);
            const R level = total * std::sqrt(static_cast<R>(49) + ic2 * ic2);
            const R state = R{2} * level + total * n.b * feed;
            const R v1    = (derived[0] + derived[1]) * state + derived[1] * feed + static_cast<R>(3);
            const R v2    = state + g * v1 + R{2};
            least         = smaller(least, level);
            return magnitude(row[2]) * feed + magnitude(row[3]) * v1 + magnitude(row[4]) * v2 + static_cast<R>(5);
        }


        /// The tails and the residue of the words. Under flush-to-zero a result below the
        /// smallest normal value, t, becomes 0: a frame is then the exact frame with something
        /// added to each state, at most 7 t to ic1 and (6 g + 5) t to ic2, and the kernel being
        /// linear, what the states can be held at is what those sum to through the filter, the
        /// sum of the norms of the transition's powers being at most kappa / (1 - rho), or
        /// 1 / (rho (1 - rho)) + sqrt(2) / (1 - rho)^2 where kappa is large. The exact tail is
        /// the frames for anything R holds to fall to the least of the sections' levels; the
        /// residue what the last section's output can then be, a float, and float's smallest
        /// positive value where it is below what a float holds.
        template <typename R>
        CATENAE_NOINLINE void tails_of(span<const svf_row<R>> rows, span<const svf_pair<R>> derived,
                                       svf_numbers& numbers) noexcept {
            std::array<section_numbers<R>, 4> all{};
            R                                 least = std::numeric_limits<R>::max();
            R                                 feed  = R{0};
            for (std::size_t s = 0; s < rows.size(); ++s) {
                feed = section_held(rows[s], derived[s], all[s], feed, least);
            }
            const span<const section_numbers<R>> sections(all.data(), rows.size());
            numbers.tail_frames           = tail_for(sections, k_range_nepers<R> - std::log(least));
            numbers.practical_tail_frames = tail_for(sections, k_practical_nepers<R>);
            const R held                  = feed * std::numeric_limits<R>::min();
            numbers.flush_residue         = held < static_cast<R>(std::numeric_limits<float>::min())
                                                ? std::numeric_limits<float>::denorm_min()
                                                : static_cast<float>(held);
        }

        /// Whether a number the response reads is not finite, or a single section's Q is not
        /// positive.
        template <typename R>
        bool any_not_finite(const svf_request<R>& request, bool one, bool morph, bool gained) noexcept {
            return !svf_finite(request.frequency) || (one && (!svf_finite(request.q) || !(request.q > R{0})))
                   || (!one && !svf_finite(request.resonance)) || (morph && !svf_finite(request.position))
                   || (gained && !svf_finite(request.gain_db));
        }

        /// Whether a number the response reads is outside the range the spec supports.
        template <typename R>
        bool any_out_of_range(const svf_request<R>& request, bool one, bool morph, bool gained) noexcept {
            return request.frequency < request.min_frequency || request.frequency > request.max_frequency
                   || (one && (request.q < static_cast<R>(0.0625) || request.q > static_cast<R>(100)))
                   || (!one && (request.resonance < R{0} || request.resonance > R{1}))
                   || (morph && (request.position < R{0} || request.position > R{1}))
                   || (gained && (request.gain_db < static_cast<R>(-24) || request.gain_db > static_cast<R>(24)))
                   || request.ramp_frames > k_svf_max_ramp_frames;
        }

        /// Section `s` of `count`: its row and its derived pair made, false where a word is not
        /// finite or outside the range the kernel is proven over, or the section is not damped.
        template <typename R>
        bool section_of(const svf_request<R>& request, std::size_t s, std::size_t count, R g, R a, R root_a,
                        svf_row<R>& row, svf_pair<R>& pair) noexcept {
            const bool one = count == 1;
            R          k   = R{1} / (one ? request.q : (count == 2 ? k_q_of_two<R>[s] : k_q_of_four<R>[s]));
            if (!one && s + 1 == count) {
                k = larger(k * (R{1} - request.resonance), k_svf_k_low<R>);
            }
            const svf_row<R> made = row_of(request, g, k, a, root_a);
            bool             ok   = made[0] >= request.g_low && made[0] <= request.g_high
                      && made[1] >= k_svf_k_low<R> && made[1] <= k_svf_k_high<R>;
            for (const R word : made) {
                ok = ok && svf_finite(word);
            }
            if (!ok) {
                return false;
            }
            row  = made;
            pair = svf_derived(made[0], made[1]);
            return svf_damped(made[0], made[1], pair[0], pair[1]);
        }

        /// The design: the spec refused or its rows made, their words checked, and the numbers
        /// of those words.
        template <typename R>
        expected<svf_numbers, status> designed(const svf_request<R>& request, span<svf_row<R>> rows,
                                               span<svf_pair<R>> derived) noexcept {
            const std::size_t count  = rows.size();
            const bool        one    = count == 1;
            const bool        gained = has_gain(request.response);
            const bool        morph  = request.response == svf_response::morph;
            if (static_cast<unsigned>(request.response) > static_cast<unsigned>(svf_response::morph)) {
                return unexpected(status::invalid_argument); // a value that names no response
            }
            if (gained && !one) {
                return unexpected(status::unsupported);
            }
            if (any_not_finite(request, one, morph, gained)) {
                return unexpected(status::invalid_argument);
            }
            if (any_out_of_range(request, one, morph, gained)) {
                return unexpected(status::out_of_range);
            }
            const R g      = g_of(request.frequency);
            const R a      = gained ? std::exp(request.gain_db * k_ln10_over_40<R>) : R{1};
            const R root_a = gained ? std::sqrt(a) : R{1};
            for (std::size_t s = 0; s < count; ++s) {
                if (!section_of(request, s, count, g, a, root_a, rows[s], derived[s])) {
                    return unexpected(status::out_of_range);
                }
            }
            const span<const svf_row<R>> made(rows.data(), count);
            const stage_latency          latency = latency_of(request, made);
            svf_numbers                  numbers = {latency.nominal, latency.deviation, 0, 0, 0.0f};
            tails_of(made, span<const svf_pair<R>>(derived.data(), count), numbers);
            if (!svf_finite(numbers.nominal_latency) || !svf_finite(numbers.latency_deviation)
                || !svf_finite(numbers.flush_residue)) {
                return unexpected(status::out_of_range);
            }
            return numbers;
        }

        // --- Fixed point: the words, their tails and their count --------------------------------
        //
        // A fixed-point design is the float one rounded to the words, in float: the words'
        // damping is taken from the integers exactly, and the forms of the tails then run in
        // float from it, with the two roundings of a frame where a float frame has its flushes.

        /// 2^-26 and 2^-30: what a row's word and a1's are worth.
        constexpr float k_row_lsb  = 1.490116119384765625e-8f;
        constexpr float k_pair_lsb = 9.31322574615478515625e-10f;

        /// The frames the count adds before it carries a partial sum into its total, so that no
        /// sum of millions of terms is made one term at a time.
        constexpr std::size_t k_count_block = 4096;

        /// 2^-100: below it the count takes a state as 0.
        constexpr float k_count_floor = 7.88860905e-31f;

        /// x rounded to the nearest integer, a tie to the even one, for x of magnitude below 2^31:
        /// the truncation and what it left, each exact.
        std::int64_t nearest(float x) noexcept {
            const auto  whole = static_cast<std::int64_t>(x);
            const float rest  = x - static_cast<float>(whole);
            const bool  odd   = whole % 2 != 0;
            // Past a half, away; at a half exactly, the one of the two that is even.
            if (rest > 0.5f || (!(rest < 0.5f) && odd)) {
                return whole + 1;
            }
            if (rest < -0.5f || (!(rest > -0.5f) && odd)) {
                return whole - 1;
            }
            return whole;
        }

        /// A float row's words, each rounded to Q5.26, a high shelf's m2 then 1 less its m0, so
        /// that its gain at DC is 1 in the words; false where a word's magnitude is 32 or more,
        /// or `g` or `k` rounds to 0. A mix the formulas make 0, 1, -1 or -2 is exact, and one
        /// they make `-k` is the negation of `k`'s word, a tie being rounded to the even integer
        /// either way.
        bool words_of(svf_response response, const svf_row<float>& row, svf_row<std::int32_t>& words) noexcept {
            constexpr std::int64_t      most = std::numeric_limits<std::int32_t>::max();
            std::array<std::int64_t, 5> w{};
            for (std::size_t j = 0; j < 5; ++j) {
                if (!(magnitude(row[j]) < 32.0f)) {
                    return false;
                }
                w[j] = nearest(row[j] * 67108864.0f);
            }
            if (response == svf_response::high_shelf) {
                w[4] = std::int64_t{k_svf_row_one} - w[2];
            }
            for (std::size_t j = 0; j < 5; ++j) {
                if (w[j] > most || w[j] < -most) {
                    return false;
                }
                words[j] = static_cast<std::int32_t>(w[j]);
            }
            return words[0] > 0 && words[1] > 0;
        }

        /// The words as numbers, a1 and a2 among them, and their `1 - a1 - g a2` from the
        /// integers, exactly in 56 fraction bits and then rounded once to a float.
        struct fixed_section {
            svf_row<float>  row;
            svf_pair<float> pair;
            float           h;
        };

        fixed_section as_numbers(const svf_row<std::int32_t>& words, const svf_pair<std::int32_t>& pair) noexcept {
            fixed_section out{};
            for (std::size_t j = 0; j < 5; ++j) {
                out.row[j] = static_cast<float>(words[j]) * k_row_lsb;
            }
            out.pair[0]             = static_cast<float>(pair[0]) * k_pair_lsb;
            out.pair[1]             = static_cast<float>(pair[1]) * k_pair_lsb;
            const std::int64_t half = (std::int64_t{k_svf_pair_one} - pair[0]) * std::int64_t{k_svf_row_one}
                                      - static_cast<std::int64_t>(words[0]) * pair[1];
            out.h = static_cast<float>(half) * (k_row_lsb * k_pair_lsb);
            return out;
        }

        /// The sum of the magnitudes of the output's response over `frames` frames to 1 added at
        /// frame 0 to one node of section `from`, through it and the sections after it, run in
        /// float from the words: `node` 0 its input, which is a joint's, 1 its `v1` and 2 its `v2`.
        float response_sum(span<const fixed_section> words, std::size_t from, int node, std::size_t frames) noexcept {
            std::array<svf_pair<float>, 4> ic{};
            float                          total = 0.0f;
            float                          block = 0.0f;
            for (std::size_t n = 0; n < frames; ++n) {
                const float hit = n == 0 ? 1.0f : 0.0f;
                float       v0  = node == 0 ? hit : 0.0f;
                for (std::size_t s = from; s < words.size(); ++s) {
                    const fixed_section& w  = words[s];
                    svf_pair<float>&     st = ic[s];
                    const bool           at = s == from;
                    const float          v3 = v0 - st[1];
                    const float          v1 = w.pair[0] * st[0] + w.pair[1] * v3 + (at && node == 1 ? hit : 0.0f);
                    const float          v2 = st[1] + w.row[0] * v1 + (at && node == 2 ? hit : 0.0f);
                    st[0]                   = 2.0f * v1 - st[0];
                    st[1]                   = 2.0f * v2 - st[1];
                    v0                      = w.row[2] * v0 + w.row[3] * v1 + w.row[4] * v2;
                    // As in the count: a state below 2^-100 is 0, so that no subnormal is computed.
                    st[0] = magnitude(st[0]) < k_count_floor ? 0.0f : st[0];
                    st[1] = magnitude(st[1]) < k_count_floor ? 0.0f : st[1];
                }
                block += magnitude(v0);
                if ((n + 1) % k_count_block == 0) {
                    total += block;
                    block = 0.0f;
                }
            }
            return total + block;
        }

        /// The tails of fixed words: the exact tail the frames in which every state falls from its
        /// limit, 180/256 of its word, to a 1,024th of the sample's last bit; the practical tail
        /// the frames to 120 dB.
        CATENAE_NOINLINE void fixed_tails_of(span<const fixed_section> words, const svf_fixed_format& format,
                                             svf_numbers& numbers) noexcept {
            std::array<section_numbers<float>, 4> all{};
            for (std::size_t s = 0; s < words.size(); ++s) {
                all[s] = numbers_of(words[s].row, words[s].pair, words[s].h);
            }
            const span<const section_numbers<float>> sections(all.data(), words.size());
            // From 180 2^(word - 8) of a state's last bit to 2^(below - 10) of it, the word's bits
            // being below + headroom + storage - 1: ln 180 + (headroom + storage + 1) ln 2.
            constexpr float ln_180        = 5.19295685f;
            const auto      doublings     = static_cast<float>(format.headroom + format.storage + 1);
            numbers.tail_frames           = tail_for(sections, ln_180 + doublings * (2.0f * k_half_ln_two<float>));
            numbers.practical_tail_frames = tail_for(sections, k_practical_nepers<float>);
        }

        /// The residue of fixed words after the exact tail, in the format's units: the most the
        /// output's integer can then be, 0 where that is 0. The output is bounded by the kernel's
        /// roundings, each section's `v1` and `g v1` and each joint off by at most half a state's
        /// last bit, each run to the output through the sections after it over `frames` frames, a
        /// part in 1,024 more; and by what the states can still hold, a 1,024th of the sample's
        /// last bit each, through each section's `c` and `d`.
        CATENAE_NOINLINE float fixed_residue_of(span<const fixed_section> words, const svf_fixed_format& format,
                                                std::size_t frames) noexcept {
            float rounding = 0.0f;
            for (std::size_t from = 0; from < words.size(); ++from) {
                for (int node = from == 0 ? 1 : 0; node < 3; ++node) {
                    rounding += 0.5f * response_sum(words, from, node, frames);
                }
            }
            // Powers of two, each exact in a float: a 1,024th of the sample's last bit in a state's,
            // a state's last bit in the sample's, and the sample's in the format's units.
            const float level = static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.below - 10));
            const float below = 1.0f / static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.below));
            const float unit  = 1.0f / static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.fraction));
            float       left  = 0.0f;
            for (const fixed_section& w : words) {
                const section_numbers<float> n = numbers_of(w.row, w.pair, w.h);
                left                           = n.c * k_root_two<float> * level + n.d * left;
            }
            return std::floor((rounding * 1.0009765625f + left) * below + 0.5f) * unit;
        }

        /// The count's running state: each section's two states, and the sums of the magnitudes
        /// of its two states and of what it hands on, this block's and those before it.
        struct count_sums {
            std::array<svf_pair<float>, 4>      ic;
            std::array<std::array<float, 3>, 4> block;
            std::array<std::array<float, 3>, 4> total;
        };

        /// One frame of the impulse response through each section, from `v0`, its magnitudes added
        /// to the block's sums.
        inline void count_frame(span<const fixed_section> words, float v0, count_sums& sums) noexcept {
            for (std::size_t s = 0; s < words.size(); ++s) {
                const fixed_section& w  = words[s];
                svf_pair<float>&     ic = sums.ic[s];
                const float          v3 = v0 - ic[1];
                const float          v1 = w.pair[0] * ic[0] + w.pair[1] * v3;
                const float          v2 = ic[1] + w.row[0] * v1;
                ic[0]                   = 2.0f * v1 - ic[0];
                ic[1]                   = 2.0f * v2 - ic[1];
                v0                      = w.row[2] * v0 + w.row[3] * v1 + w.row[4] * v2;
                // A state that has fallen below 2^-100 adds nothing a sum can hold: it is zero
                // here, so that a thread that does not flush to zero computes no subnormal, at a
                // hundred times the cost on some cores.
                ic[0] = magnitude(ic[0]) < k_count_floor ? 0.0f : ic[0];
                ic[1] = magnitude(ic[1]) < k_count_floor ? 0.0f : ic[1];
                sums.block[s][0] += magnitude(ic[0]);
                sums.block[s][1] += magnitude(ic[1]);
                sums.block[s][2] += magnitude(v0);
            }
        }

        /// The block's sums moved into the totals, and whether a state's total or a joint's, times
        /// `scale`, passes its limit, in full scales.
        inline bool passes_limits(std::size_t count, count_sums& sums, float state, float joint_limit,
                                  float scale) noexcept {
            for (std::size_t s = 0; s < count; ++s) {
                for (std::size_t j = 0; j < 3; ++j) {
                    sums.total[s][j] += sums.block[s][j];
                    sums.block[s][j] = 0.0f;
                }
                const bool joint = s + 1 < count && sums.total[s][2] * scale > joint_limit;
                if (sums.total[s][0] * scale > state || sums.total[s][1] * scale > state || joint) {
                    return true;
                }
            }
            return false;
        }

        /// Whether a fixed design's states and joints stay within their limits for every input
        /// within full scale: the sums of the magnitudes of the impulse responses from the input
        /// to each section's two states and to each joint, run in float from the words over
        /// `frames` frames, a part in 1,024 more (`raised`), against 180/256 and 64/256 of the
        /// state's word, 180 and 64 full scales at 8 bits of headroom and 45 and 16 at 6.
        CATENAE_NOINLINE bool within_limits(span<const fixed_section> words, std::size_t frames,
                                            const svf_fixed_format& format, float raised = 1.0009765625f) noexcept {
            const float scale = static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.headroom)) / 256.0f;
            const float state = 180.0f * scale;
            const float joint = 64.0f * scale;
            count_sums  sums{};
            for (std::size_t n = 0; n < frames; ++n) {
                count_frame(words, n == 0 ? 1.0f : 0.0f, sums);
                if (((n + 1) % k_count_block == 0 || n + 1 == frames)
                    && passes_limits(words.size(), sums, state, joint, raised)) {
                    return false;
                }
            }
            return true;
        }

        /// The float design's rows rounded to the words, `a1` and `a2` by the reciprocal, the
        /// words checked and each section's numbers for the count; the float design's numbers,
        /// or the status. Out of line, so that its float rows are not in the frame of the
        /// designer that counts. The float design is made through `svf_designed`, whose comment
        /// says why.
        CATENAE_NOINLINE expected<svf_numbers, status> words_of_float(const svf_request<float>&    request,
                                                                      span<svf_row<std::int32_t>>  rows,
                                                                      span<svf_pair<std::int32_t>> derived,
                                                                      span<fixed_section>          sections) noexcept {
            const std::size_t                   count = rows.size();
            std::array<svf_row<float>, 4>       made{};
            std::array<svf_pair<float>, 4>      pairs{};
            const expected<svf_numbers, status> designed_float = svf_designed(
                request, span<svf_row<float>>(made.data(), count), span<svf_pair<float>>(pairs.data(), count));
            if (!designed_float) {
                return unexpected(designed_float.error());
            }
            for (std::size_t s = 0; s < count; ++s) {
                if (!words_of(request.response, made[s], rows[s]) || !svf_sum_fits(rows[s])) {
                    return unexpected(status::out_of_range);
                }
                derived[s] = svf_derived(rows[s][0], rows[s][1]);
                if (!svf_damped(rows[s][0], rows[s][1], derived[s][0], derived[s][1])) {
                    return unexpected(status::out_of_range);
                }
                sections[s] = as_numbers(rows[s], derived[s]);
            }
            return *designed_float;
        }

        /// The fixed-point design: the float one's rows rounded to the words, the count made, and
        /// the numbers of those words with the float design's latency.
        expected<svf_numbers, status> designed_fixed(const svf_request<float>& request, const svf_fixed_format& format,
                                                     span<svf_row<std::int32_t>>  rows,
                                                     span<svf_pair<std::int32_t>> derived) noexcept {
            const std::size_t                   count = rows.size();
            std::array<fixed_section, 4>        sections{};
            const expected<svf_numbers, status> made =
                words_of_float(request, rows, derived, span<fixed_section>(sections.data(), count));
            if (!made) {
                return unexpected(made.error());
            }
            const span<const fixed_section> words(sections.data(), count);
            svf_numbers                     numbers = {made->nominal_latency, made->latency_deviation, 0, 0, 0.0f};
            fixed_tails_of(words, format, numbers);
            if (!within_limits(words, numbers.practical_tail_frames, format)) {
                return unexpected(status::out_of_range);
            }
            numbers.flush_residue = fixed_residue_of(words, format, numbers.practical_tail_frames);
            return numbers;
        }


        // --- A controlled design: the numbers over a range, and fixed point's count -----------

        /// 2^-1/2, and 2^1/64 and 2^-1/64: the steps of a range's points.
        template <typename R>
        constexpr R     k_root_half = static_cast<R>(0.70710678118654752);
        constexpr float k_up_64th   = 1.0108892860517005f;
        constexpr float k_down_64th = 0.9892280131939755f;

        /// A shelf's factor: the row's `g` over its corner's, as `row_of` makes it.
        template <typename R>
        R shelf_factor(const svf_request<R>& request) noexcept {
            if (request.response != svf_response::low_shelf && request.response != svf_response::high_shelf) {
                return R{1};
            }
            const R root_a = std::sqrt(std::exp(request.gain_db * k_ln10_over_40<R>));
            return request.response == svf_response::high_shelf ? root_a : R{1} / root_a;
        }

        /// Whether x is exactly v, compared as no float compares unsafely.
        template <typename R>
        constexpr bool exactly(R x, R v) noexcept {
            return !(x < v) && !(x > v);
        }

        /// The corner at which the row's `g`, the fit's times `factor`, is 1: a quarter of the rate
        /// where the factor is 1.
        template <typename R>
        R unit_g_corner(R factor) noexcept {
            return exactly(factor, R{1}) ? static_cast<R>(0.25) : std::atan(R{1} / factor) / k_svf_pi<R>;
        }

        /// The points two to the octave down from `highest` and above `lowest`, each given to
        /// `visit` in turn: `highest` times 2^-j/2, whole octaves exactly and a half one by the root
        /// of a half; false at the first that `visit` refuses.
        template <typename R, typename Visit>
        bool for_each_octave_point(R lowest, R highest, Visit&& visit) noexcept {
            R octave = highest;
            for (int j = 1;; ++j) {
                if (j % 2 == 0) {
                    octave = octave * static_cast<R>(0.5);
                }
                const R at = j % 2 == 0 ? octave : octave * k_root_half<R>;
                if (!(at > lowest)) {
                    return true;
                }
                if (!visit(at)) {
                    return false;
                }
            }
        }

        /// A range's report points: its two ends, two to the octave down from the upper end, and
        /// the corner at which the row's `g` is 1 where the range holds it, each given to `visit`
        /// in turn; false at the first that `visit` refuses.
        template <typename R, typename Visit>
        bool for_each_report_point(R lowest, R highest, R factor, Visit&& visit) noexcept {
            if (!visit(lowest) || !visit(highest) || !for_each_octave_point(lowest, highest, visit)) {
                return false;
            }
            const R at = unit_g_corner(factor);
            return !(lowest < at && at < highest) || visit(at);
        }

        /// A design's numbers widened by another's: the latency's deviation to cover `other`'s
        /// band about the nominal `rest`, the tails and the residue the larger.
        void widen(svf_numbers& over, const svf_numbers& other, float rest) noexcept {
            const float apart =
                other.nominal_latency > rest ? other.nominal_latency - rest : rest - other.nominal_latency;
            const float need           = apart + other.latency_deviation;
            over.latency_deviation     = need > over.latency_deviation ? need : over.latency_deviation;
            over.tail_frames           = other.tail_frames > over.tail_frames ? other.tail_frames : over.tail_frames;
            over.practical_tail_frames = other.practical_tail_frames > over.practical_tail_frames
                                             ? other.practical_tail_frames
                                             : over.practical_tail_frames;
            over.flush_residue = other.flush_residue > over.flush_residue ? other.flush_residue : over.flush_residue;
        }

        /// The numbers of the design `request` asks for, of `sections` sections, its rows in a
        /// frame of their own.
        template <typename R>
        CATENAE_NOINLINE expected<svf_numbers, status> numbers_at(const svf_request<R>& request,
                                                                  std::size_t           sections) noexcept;

        /// The numbers of a float or double controlled design over its range.
        template <typename R>
        expected<svf_numbers, status> controlled_numbers(const svf_request<R>&       request,
                                                         const svf_range_request<R>& range,
                                                         std::size_t                 sections) noexcept {
            for (const R end : {range.lowest, range.highest}) {
                const R g = svf_fit_g(end + end) * range.factor;
                if (!(g >= request.g_low && g <= request.g_high)) {
                    return unexpected(status::out_of_range);
                }
            }
            const expected<svf_numbers, status> rest = numbers_at(request, sections);
            if (!rest) {
                return unexpected(rest.error());
            }
            svf_numbers    over  = rest.value_or(svf_numbers{});
            status         error = status::out_of_range;
            svf_request<R> at    = request;
            const bool all = for_each_report_point(range.lowest, range.highest, range.factor, [&](R corner) noexcept {
                at.frequency                              = corner;
                const expected<svf_numbers, status> there = numbers_at(at, sections);
                if (!there) {
                    error = there.error();
                    return false;
                }
                widen(over, there.value_or(svf_numbers{}), over.nominal_latency);
                return true;
            });
            if (!all) {
                return unexpected(error);
            }
            return over;
        }

        /// A q31 word of a corner in cycles per sample, twice it: the nearest, or rounded up or
        /// down, as a float's exact multiple of 2^-32.
        enum class rounding { nearest, up, down };

        std::int32_t word_of_corner(float corner, rounding how) noexcept {
            const float  x     = corner * 4294967296.0f; // exact: a power of two
            const auto   whole = static_cast<std::int64_t>(x);
            const float  rest  = x - static_cast<float>(whole);
            std::int64_t w     = whole;
            if (how == rounding::nearest) {
                w = nearest(x);
            }
            else if (how == rounding::up && rest > 0.0f) {
                w = whole + 1;
            }
            constexpr std::int64_t most = std::numeric_limits<std::int32_t>::max();
            return static_cast<std::int32_t>(w > most ? most : (w < 0 ? 0 : w));
        }

        /// A corner in cycles per sample of a q31 word, the nearest float.
        float corner_of_word(std::int32_t w) noexcept {
            return static_cast<float>(w) * 2.3283064365386963e-10f; // 2^-32
        }

        /// A fixed section's words at a control's word: the design's row with the fit's `g` times
        /// the factor, `a1` and `a2` its quotient's; false where the words are not damped as the row
        /// asks or `g` leaves the makers' bounds.
        bool words_at(span<const svf_row<std::int32_t>> rows, std::int32_t control, std::int32_t factor,
                      const svf_request<float>& request, span<fixed_section> sections) noexcept {
            const std::int32_t g = svf_times_factor(svf_fit_g_q26(control), factor);
            if (g < svf_word_of(request.g_low) || g > svf_word_of(request.g_high)) {
                return false;
            }
            for (std::size_t s = 0; s < rows.size(); ++s) {
                svf_row<std::int32_t> row         = rows[s];
                row[0]                            = g;
                const svf_pair<std::int32_t> pair = svf_derived(row[0], row[1]);
                if (!svf_damped(row[0], row[1], pair[0], pair[1])) {
                    return false;
                }
                sections[s] = as_numbers(row, pair);
            }
            return true;
        }

        /// Whether the sums at a control's word, raised by `raised`, are within the format's limits.
        CATENAE_NOINLINE bool counted_at(span<const svf_row<std::int32_t>> rows, std::int32_t control,
                                         std::int32_t factor, const svf_request<float>& request,
                                         const svf_fixed_format& format, float raised) noexcept {
            std::array<fixed_section, 4> sections{};
            const span<fixed_section>    section_span(sections.data(), rows.size());
            if (!words_at(rows, control, factor, request, section_span)) {
                return false;
            }
            const span<const fixed_section> words(sections.data(), rows.size());
            svf_numbers                     numbers{};
            fixed_tails_of(words, format, numbers);
            return within_limits(words, numbers.practical_tail_frames, format, raised);
        }

        /// The count's points of a range of words, each given to `visit` as a word: the two ends,
        /// two to the octave down from the upper end, and each corner at which the row's `g` is the
        /// tangent of pi p/q, q up to 24, with a point a 64th of an octave either side of it, each
        /// that is inside the range; false at the first that `visit` refuses.
        template <typename Visit>
        bool for_each_count_point(const svf_control_words& words, float factor, Visit&& visit) noexcept {
            const float low    = corner_of_word(words.lowest);
            const float high   = corner_of_word(words.highest);
            const auto  inside = [&](float corner) noexcept {
                const std::int32_t w = word_of_corner(corner, rounding::nearest);
                return w < words.lowest || w > words.highest || visit(w);
            };
            if (!visit(words.lowest) || !visit(words.highest)) {
                return false;
            }
            if (!for_each_octave_point(low, high, inside)) {
                return false;
            }
            for (int q = 2; q <= 24; ++q) {
                for (int p = 1; 2 * p < q; ++p) {
                    int a = p;
                    int b = q;
                    while (b != 0) {
                        const int t = a % b;
                        a           = b;
                        b           = t;
                    }
                    if (a != 1) {
                        continue;
                    }
                    const float fraction = static_cast<float>(p) / static_cast<float>(q);
                    const float corner =
                        exactly(factor, 1.0f)
                            ? fraction
                            : std::atan(std::tan(k_svf_pi<float> * fraction) / factor) / k_svf_pi<float>;
                    if (!inside(corner) || !inside(corner * k_down_64th) || !inside(corner * k_up_64th)) {
                        return false;
                    }
                }
            }
            return true;
        }

        template <typename R>
        expected<svf_numbers, status> numbers_at(const svf_request<R>& request, std::size_t sections) noexcept {
            std::array<svf_row<R>, 4>  rows{};
            std::array<svf_pair<R>, 4> derived{};
            return svf_designed(request, span<svf_row<R>>(rows.data(), sections),
                                span<svf_pair<R>>(derived.data(), sections));
        }

        /// A fixed-point design's numbers at a control's word: the float designer's latency at its
        /// corner, and the tails and the residue of the words at the fit's `g`.
        CATENAE_NOINLINE bool fixed_numbers_at(span<const svf_row<std::int32_t>> rows, std::int32_t control,
                                               std::int32_t factor, const svf_request<float>& request,
                                               const svf_fixed_format& format, svf_numbers& numbers) noexcept {
            svf_request<float> at                     = request;
            at.frequency                              = corner_of_word(control);
            const expected<svf_numbers, status> there = numbers_at(at, rows.size());
            std::array<fixed_section, 4>        sections{};
            if (!there
                || !words_at(rows, control, factor, request, span<fixed_section>(sections.data(), rows.size()))) {
                return false;
            }
            const span<const fixed_section> words(sections.data(), rows.size());
            numbers = there.value_or(svf_numbers{});
            fixed_tails_of(words, format, numbers);
            numbers.flush_residue = fixed_residue_of(words, format, numbers.practical_tail_frames);
            return true;
        }

        /// A fixed-point controlled design's numbers: the count over the range, then the numbers
        /// over the report's points, the latency the float designer's and the tails and the
        /// residue the words'.
        expected<svf_numbers, status> controlled_fixed(const svf_request<float>&         request,
                                                       const svf_fixed_format&           format,
                                                       span<const svf_row<std::int32_t>> rows,
                                                       const svf_control_words& words, std::int32_t factor) noexcept {
            const float raised      = words.lowest == words.highest ? 1.0009765625f : 1.0009765625f * 1.0625f;
            const float real_factor = static_cast<float>(factor) * k_pair_lsb;
            const bool  counted     = for_each_count_point(words, real_factor, [&](std::int32_t w) noexcept {
                return counted_at(rows, w, factor, request, format, raised);
            });
            const expected<svf_numbers, status> rest = numbers_at(request, rows.size());
            if (!rest) {
                return unexpected(rest.error());
            }
            if (!counted) {
                return unexpected(status::out_of_range);
            }
            // value_or and not *: a checked accessor left the trap's body in this object, which
            // an image that links no handler, the designers' probe, cannot link.
            const svf_numbers at_rest = rest.value_or(svf_numbers{});
            svf_numbers       over{at_rest.nominal_latency, at_rest.latency_deviation, 0, 0, 0.0f};
            const auto        one = [&](std::int32_t w) noexcept {
                svf_numbers numbers{};
                if (!fixed_numbers_at(rows, w, factor, request, format, numbers)) {
                    return false;
                }
                widen(over, numbers, at_rest.nominal_latency);
                return true;
            };
            const bool all =
                one(words.rest)
                && for_each_report_point(
                    corner_of_word(words.lowest), corner_of_word(words.highest), real_factor,
                    [&](float corner) noexcept {
                        const std::int32_t w = word_of_corner(corner, rounding::nearest);
                        return one(w < words.lowest ? words.lowest : w > words.highest ? words.highest : w);
                    });
            if (!all) {
                return unexpected(status::out_of_range);
            }
            return over;
        }

    } // namespace

    // Out of line, so that the fixed-point designer that calls it does not take it in and give
    // `designed<float>` a second caller: with one, that is inlined here, as a float image has it.
    CATENAE_NOINLINE expected<svf_numbers, status>
    svf_designed(const svf_request<float>& request, span<svf_row<float>> rows, span<svf_pair<float>> derived) noexcept {
        return designed<float>(request, rows, derived);
    }

    expected<svf_numbers, status> svf_designed(const svf_request<double>& request, span<svf_row<double>> rows,
                                               span<svf_pair<double>> derived) noexcept {
        return designed<double>(request, rows, derived);
    }

    expected<svf_numbers, status> svf_designed_fixed(const svf_request<float>& request, const svf_fixed_format& format,
                                                     span<svf_row<std::int32_t>>  rows,
                                                     span<svf_pair<std::int32_t>> derived) noexcept {
        return designed_fixed(request, format, rows, derived);
    }


    float svf_shelf_factor(const svf_request<float>& request) noexcept {
        return shelf_factor(request);
    }

    double svf_shelf_factor(const svf_request<double>& request) noexcept {
        return shelf_factor(request);
    }

    expected<svf_numbers, status> svf_controlled_numbers(const svf_request<float>&       request,
                                                         const svf_range_request<float>& range,
                                                         std::size_t                     sections) noexcept {
        return controlled_numbers(request, range, sections);
    }

    expected<svf_numbers, status> svf_controlled_numbers(const svf_request<double>&       request,
                                                         const svf_range_request<double>& range,
                                                         std::size_t                      sections) noexcept {
        return controlled_numbers(request, range, sections);
    }

    svf_control_words svf_control_words_of(float lowest, float highest, float rest) noexcept {
        if (exactly(lowest, highest)) {
            const std::int32_t w = word_of_corner(lowest, rounding::nearest);
            return {w, w, w};
        }
        const std::int32_t low  = word_of_corner(lowest, rounding::up);
        const std::int32_t high = word_of_corner(highest, rounding::down);
        const std::int32_t at   = word_of_corner(rest, rounding::nearest);
        return {low, high, at < low ? low : (at > high ? high : at)};
    }

    expected<svf_numbers, status> svf_controlled_fixed(const svf_request<float>&         request,
                                                       const svf_fixed_format&           format,
                                                       span<const svf_row<std::int32_t>> rows,
                                                       const svf_control_words& words, std::int32_t factor) noexcept {
        return controlled_fixed(request, format, rows, words, factor);
    }

} // namespace detail


CATENAE_END_NAMESPACE
