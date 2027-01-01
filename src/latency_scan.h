/// @file latency_scan.h
/// @brief A design's latency from the words it holds: the delay at a reference and its largest
/// departure over the band, each read by the response kernel (a private header of the compiled
/// core).
//
// Copyright 2026 Timothy Place
//
// One scan for every designer that states a latency. Its points are tangents, x = tan(pi f):
//   about each section's denominator's corner, four octaves each way at eight to the octave (a
//     section whose corner is within a 16th of an octave of an earlier one's shares that grid);
//   nine across the corner's width, which its damping sets;
//   the gain's peak and its mirror about the corner;
//   nine across the numerator's corner;
//   where a quadratic's two roots are real and apart, four octaves each way about each root's own
//     corner, at eight to the octave: the first grid is about their geometric mean, which two real
//     poles 33 times either side of it (a Q of 0.03) leave empty (a root's corner within a 16th of
//     an octave of a grid's centre shares that grid, as a section's corner does);
//   DC and Nyquist;
//   and each edge of the band, found by bisection between the two points it lies between, DC and
//     Nyquist among them (towards DC from 2^-40 of the lowest point, towards Nyquist to 2^40 of
//     the highest).
// The band is where the power gain is at least 0.4921875 of its largest over those points: half
// power less a sixty-fourth, since at half power exactly a Butterworth's cutoff is a tie that two
// readers would break differently. A response with no stopband is read everywhere.
//
// A point is held in float: where the points lie needs no more, and what is read at them is read
// in R, the reader's type. The points are met in ascending order, merged from their runs by each
// run's next point, a point met twice read once, and none is kept. Inside the band the power and
// the delay are read together, since the delay's two square magnitudes are the power's.
//
// The band's floor is of the largest gain over every point, which a pass over them all would
// find. That pass is not made where it need not be: the largest is first taken over DC, Nyquist
// and each section's points across its corners and at its peak, where it most often is, and the
// walk, which reads every point's gain, compares each with it and leaves the band's edges to its
// end. A grid's point beside a peak often passes the likely largest by a rounding: the floor is
// then of that point's gain, the edges are sought by it, and the walk stands wherever no point it
// took into the band is under that floor. Where one is, or a point passes the likely largest by a
// 1,024th, the points are walked again by the settled floor. Either way the answer is the one the
// pass would give.
//
// Every function here stays within the 512 bytes of stack a function of the compiled core may
// take: the marks and the walk's runs are in frames of their own, sized by the most sections the
// caller names.

#ifndef CATENAE_SRC_LATENCY_SCAN_H
#define CATENAE_SRC_LATENCY_SCAN_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/compiler.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/namespace.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The eight points of an octave, 2^(j/8), and 2^-4 to 2^4.
    inline constexpr std::array<float, 8> k_scan_octave  = {1.0f,
                                                            1.0905077326652577f,
                                                            1.189207115002721f,
                                                            1.2968395546510096f,
                                                            1.4142135623730951f,
                                                            1.5422108254079407f,
                                                            1.681792830507429f,
                                                            1.8340080864093424f};
    inline constexpr std::array<float, 9> k_scan_octaves = {0.0625f, 0.125f, 0.25f, 0.5f, 1.0f,
                                                            2.0f,    4.0f,   8.0f,  16.0f};

    /// A grid's 65 points as parts of its centre, 2^((i - 32) / 8): an octave's eight times a
    /// power of two, which is exact.
    constexpr std::array<float, 65> scan_grid() noexcept {
        std::array<float, 65> out{};
        for (std::size_t i = 0; i < 65; ++i) {
            out[i] = k_scan_octave[i % 8] * k_scan_octaves[i / 8];
        }
        return out;
    }

    inline constexpr std::array<float, 65> k_scan_grid = detail::scan_grid();

    /// How far from its centre each point across a corner is, in halves of its width.
    inline constexpr std::array<float, 9> k_scan_skirt = {-1.0f,  -0.5f, -0.25f, -0.125f, 0.0f,
                                                          0.125f, 0.25f, 0.5f,   1.0f};

    /// A grid's points, the bisections that find an edge, how far past the end points an edge is
    /// sought, and a 16th of an octave either way.
    inline constexpr std::size_t k_scan_grid_points = 65;
    inline constexpr int         k_scan_bisections  = 24;
    inline constexpr float       k_scan_reach       = 9.094947017729282e-13f; // 2^-40
    inline constexpr float       k_scan_near_low    = 0.957603281f;           // 2^(-1/16)
    inline constexpr float       k_scan_near_high   = 1.044273782f;           // 2^(1/16)

    /// The runs a section brings, at most seven of these eight: a peak needs complex roots or
    /// nearly so, and the denominator's two real roots need them apart.
    inline constexpr std::size_t k_scan_kinds = 8;
    inline constexpr std::size_t k_scan_runs  = 7;

    /// What a section's words say of where its response turns, as tangents.
    struct scan_marks {
        float                corner;     ///< the denominator's corner
        float                width;      ///< its damping, at most 1
        float                peak;       ///< where its gain peaks, as a part of the corner; 0 where it does not
        float                zero;       ///< the numerator's corner; 0 where it has none
        float                zero_width; ///< its damping, at most 1
        std::array<float, 4> roots; ///< the corners of the denominator's two real roots, then the numerator's; 0: none
        bool                 grid;  ///< whether it brings a grid about its corner
    };

    /// The corners of a quadratic's two real roots, as tangents, into `first` and `second`; 0
    /// where a root is complex, at 0 or at infinity, or within a 16th of an octave of the
    /// quadratic's own corner.
    template <typename R>
    void scan_real_roots(const s_quadratic<R>& q, float& first, float& second) noexcept {
        const R c0    = detail::response_magnitude(q[0]);
        const R c1    = detail::response_magnitude(q[1]);
        const R c2    = detail::response_magnitude(q[2]);
        first         = 0.0f;
        second        = 0.0f;
        const R under = c1 * c1 - static_cast<R>(4) * q[0] * q[2];
        if (!(c1 > R{0}) || !(under > R{0})) {
            return;
        }
        const R     half   = (c1 + std::sqrt(under)) / R{2};
        const float corner = c0 > R{0} && c2 > R{0} ? static_cast<float>(std::sqrt(c0 / c2)) : 0.0f;
        const auto  keep   = [corner](R x) noexcept {
            const auto  f = static_cast<float>(x);
            const float r = corner > 0.0f ? f / corner : 0.0f;
            return f > 0.0f && f < std::numeric_limits<float>::max() && !(r > k_scan_near_low && r < k_scan_near_high)
                          ? f
                          : 0.0f;
        };
        first  = keep(c0 / half);
        second = c2 > R{0} ? keep(half / c2) : 0.0f;
    }

    /// A section's marks; whether it brings a grid is the caller's to say.
    template <typename R>
    scan_marks scan_marks_of(const s_section<R>& s) noexcept {
        scan_marks m      = {1.0f, 1.0f, 0.0f, 0.0f, 0.0f, {}, true};
        const R    across = s.d[0] * s.d[2];
        if (across > R{0}) {
            const R k = s.d[1] / std::sqrt(across);
            m.corner  = static_cast<float>(std::sqrt(s.d[0] / s.d[2]));
            m.width   = static_cast<float>(k < R{1} ? k : R{1});
            if (k * k < R{2}) {
                m.peak = static_cast<float>(std::sqrt(R{1} - k * k / R{2}));
            }
        }
        const R zeros = s.n[0] * s.n[2];
        if (zeros > R{0}) {
            const R k    = detail::response_magnitude(s.n[1]) / std::sqrt(zeros);
            m.zero       = static_cast<float>(std::sqrt(s.n[0] / s.n[2]));
            m.zero_width = static_cast<float>(k < R{1} ? k : R{1});
        }
        detail::scan_real_roots(s.d, m.roots[0], m.roots[1]);
        detail::scan_real_roots(s.n, m.roots[2], m.roots[3]);
        return m;
    }

    /// Whether two tangents are within a 16th of an octave of each other.
    constexpr bool scan_near(float a, float b) noexcept {
        const float ratio = a / b;
        return ratio > k_scan_near_low && ratio < k_scan_near_high;
    }

    /// Whether root r of section s lies beside a section's grid, or beside a root before it: one
    /// of an earlier section, or an earlier one of its own.
    inline bool scan_root_shared(const scan_marks* marks, std::size_t count, std::size_t s, std::size_t r) noexcept {
        const float root = marks[s].roots[r];
        for (std::size_t e = 0; e < count; ++e) {
            if (marks[e].grid && detail::scan_near(root, marks[e].corner)) {
                return true;
            }
        }
        for (std::size_t e = 0; e <= s; ++e) {
            for (std::size_t q = 0; q < (e < s ? std::size_t{4} : r); ++q) {
                if (marks[e].roots[q] > 0.0f && detail::scan_near(root, marks[e].roots[q])) {
                    return true;
                }
            }
        }
        return false;
    }

    /// Every section's marks into `marks`. A grid whose centre is within a 16th of an octave of
    /// an earlier grid's brings no points of its own: a section's corner beside an earlier
    /// section's, and a real root's corner beside any section's grid or an earlier root's.
    template <typename R>
    void scan_mark(span<const s_section<R>> sections, scan_marks* marks) noexcept {
        for (std::size_t s = 0; s < sections.size(); ++s) {
            marks[s] = detail::scan_marks_of(sections[s]);
            for (std::size_t e = 0; e < s; ++e) {
                if (marks[e].grid && detail::scan_near(marks[s].corner, marks[e].corner)) {
                    marks[s].grid = false;
                }
            }
        }
        for (std::size_t s = 0; s < sections.size(); ++s) {
            for (std::size_t r = 0; r < 4; ++r) {
                if (marks[s].roots[r] > 0.0f && detail::scan_root_shared(marks, sections.size(), s, r)) {
                    marks[s].roots[r] = 0.0f;
                }
            }
        }
    }

    /// How many points a section's run of a kind has: 0 its grid, 1 across its corner, 2 its
    /// peak and the mirror, 3 across its numerator's corner, 4 to 7 the grid of a real root.
    inline std::size_t scan_run_count(const scan_marks& m, std::size_t kind) noexcept {
        switch (kind) {
        case 0:
            return m.grid ? k_scan_grid_points : std::size_t{0};
        case 1:
            return 9;
        case 2:
            return m.peak > 0.0f ? std::size_t{2} : std::size_t{0};
        case 3:
            return m.zero > 0.0f ? std::size_t{9} : std::size_t{0};
        default:
            return m.roots[kind - 4] > 0.0f ? k_scan_grid_points : std::size_t{0};
        }
    }

    /// The i-th point of a run, ascending in i; it may be 0, or past what a float holds.
    inline float scan_run_point(const scan_marks& m, std::size_t kind, std::size_t i) noexcept {
        switch (kind) {
        case 0:
            return m.corner * k_scan_grid[i];
        case 1:
            return m.corner * (1.0f + k_scan_skirt[i] * m.width);
        case 2:
            return i == 0 ? m.corner * m.peak : m.corner / m.peak;
        case 3:
            return m.zero * (1.0f + k_scan_skirt[i] * m.zero_width);
        default:
            return m.roots[kind - 4] * k_scan_grid[i];
        }
    }

    /// Whether a tangent is a point of the scan: above 0 and finite.
    constexpr bool scan_is_point(float t) noexcept {
        return t > 0.0f && t < std::numeric_limits<float>::max();
    }

    /// A tangent as the reader's point, p over q, the larger of the two 1.
    template <typename R>
    constexpr response_point<R> scan_point(R t) noexcept {
        return t <= R{1} ? response_point<R>{t, R{1}} : response_point<R>{R{1}, R{1} / t};
    }

    /// DC and Nyquist: a tangent of 0, and of 1 over 0.
    template <typename R>
    inline constexpr response_point<R> k_scan_dc = {R{0}, R{1}};
    template <typename R>
    inline constexpr response_point<R> k_scan_nyquist = {R{1}, R{0}};

    // The three readings take a point and not its terms: two numbers pass in registers where
    // four are packed and unpacked.

    template <typename R>
    CATENAE_NOINLINE R scan_power(span<const s_section<R>> sections, response_point<R> point) noexcept {
        return detail::sections_power(sections.data(), sections.size(), detail::response_terms_of(point));
    }

    template <typename R>
    CATENAE_NOINLINE R scan_delay(span<const s_section<R>> sections, response_point<R> point) noexcept {
        return detail::sections_delay(sections.data(), sections.size(), detail::response_terms_of(point));
    }

    /// The cascade's power gain and its delay at a point, the same bits as the two above.
    template <typename R>
    CATENAE_NOINLINE section_reading<R> scan_read(span<const s_section<R>> sections, response_point<R> point) noexcept {
        const response_terms<R> at  = detail::response_terms_of(point);
        section_reading<R>      out = {R{1}, R{0}};
        for (const s_section<R>& s : sections) {
            const section_reading<R> here = detail::section_read(s, at);
            out.power *= here.power;
            out.delay += here.delay;
        }
        return out;
    }

    /// The edges of the band a walk keeps until the floor is settled, and by how much a gain must
    /// pass the likely largest to end the walk: a 1,024th.
    inline constexpr std::size_t k_scan_edges = 6;
    inline constexpr float       k_scan_clear = 0.0009765625f;

    /// What a walk reads by and what it finds.
    template <typename R>
    struct scan_band {
        R    nominal;    ///< the delay at the reference
        R    floor;      ///< the least power gain that is in the band
        R    at_dc;      ///< the power gain at DC
        R    at_nyquist; ///< and at Nyquist
        R    most;       ///< the largest power gain met
        bool everywhere; ///< no stopband: every point is in the band
        bool settled;    ///< `most` is the largest over every point
        bool again;      ///< the walk's answer is none: the points are to be walked by the floor of `most`
    };

    /// The largest power gain where it most often is: at DC, at Nyquist and over every section's
    /// points across its corners and at its peak. The grids' points are left to the walk, which
    /// says when one of them is larger.
    template <typename R>
    CATENAE_NOINLINE void scan_likely_largest(span<const s_section<R>> sections, const scan_marks* marks,
                                              scan_band<R>& band) noexcept {
        band.at_dc      = detail::scan_power(sections, k_scan_dc<R>);
        band.at_nyquist = detail::scan_power(sections, k_scan_nyquist<R>);
        R most          = band.at_dc > band.at_nyquist ? band.at_dc : band.at_nyquist;
        for (std::size_t s = 0; s < sections.size(); ++s) {
            for (std::size_t kind = 1; kind < 4; ++kind) {
                const std::size_t count = detail::scan_run_count(marks[s], kind);
                for (std::size_t i = 0; i < count; ++i) {
                    const float t = detail::scan_run_point(marks[s], kind, i);
                    if (detail::scan_is_point(t)) {
                        const R here = detail::scan_power(sections, detail::scan_point(static_cast<R>(t)));
                        most         = here > most ? here : most;
                    }
                }
            }
        }
        band.most = most;
    }

    /// The scan's points above 0 in ascending order, each met once: the sections' runs merged by
    /// their next points. It views the marks and the caller's storage, a float and three bytes a
    /// run.
    class scan_walk {
      public:
        /// Out of line: taken into the frame that holds the runs, it took that frame past 512 bytes.
        CATENAE_NOINLINE scan_walk(const scan_marks* marks, std::size_t sections, float* heads,
                                   std::uint8_t* runs) noexcept
        : m_marks(marks)
        , m_heads(heads)
        , m_runs(runs) {
            for (std::size_t s = 0; s < sections; ++s) {
                std::size_t brought = 0;
                for (std::size_t kind = 0; kind < k_scan_kinds && brought < k_scan_runs; ++kind) {
                    const std::size_t count = detail::scan_run_count(marks[s], kind);
                    if (count != 0) {
                        std::uint8_t* const run = m_runs + 3 * m_live;
                        run[0]                  = static_cast<std::uint8_t>(s * k_scan_kinds + kind);
                        run[1]                  = 0;
                        run[2]                  = static_cast<std::uint8_t>(count);
                        ++m_live;
                        ++brought;
                        static_cast<void>(settle(m_live - 1));
                    }
                }
            }
        }

        /// The next point into `t`, or false when there are no more. The run whose head is the
        /// least is sought only when the run last taken from has passed the least of the others'.
        bool next(float& t) noexcept {
            while (m_live != 0) {
                if (m_from >= m_live) {
                    m_from  = 0;
                    m_bound = std::numeric_limits<float>::max();
                    for (std::size_t r = 1; r < m_live; ++r) {
                        if (m_heads[r] < m_heads[m_from]) {
                            m_bound = m_heads[m_from];
                            m_from  = r;
                        }
                        else if (m_heads[r] < m_bound) {
                            m_bound = m_heads[r];
                        }
                    }
                }
                const std::size_t from = m_from;
                const float       low  = m_heads[from];
                ++m_runs[3 * from + 1];
                if (!settle(from) || m_heads[from] > m_bound) {
                    m_from = k_none;
                }
                if (low > m_last) {
                    m_last = low;
                    t      = low;
                    return true;
                }
            }
            return false;
        }

      private:
        static constexpr std::size_t k_none = 255;

        /// Run r's head at its cursor, past any tangent that is no point. A run with no more
        /// gives its place to the last, and false is returned.
        bool settle(std::size_t r) noexcept {
            std::uint8_t* const run  = m_runs + 3 * r;
            const scan_marks&   m    = m_marks[run[0] / k_scan_kinds];
            const std::size_t   kind = run[0] % k_scan_kinds;
            while (run[1] < run[2]) {
                const float t = detail::scan_run_point(m, kind, run[1]);
                if (detail::scan_is_point(t)) {
                    m_heads[r] = t;
                    return true;
                }
                ++run[1];
            }
            --m_live;
            m_heads[r]               = m_heads[m_live];
            const std::uint8_t* last = m_runs + 3 * m_live;
            run[0]                   = last[0];
            run[1]                   = last[1];
            run[2]                   = last[2];
            return false;
        }

        const scan_marks* m_marks;
        float*            m_heads;
        std::uint8_t*     m_runs;
        std::size_t       m_live  = 0;
        std::size_t       m_from  = k_none;
        float             m_bound = 0.0f;
        float             m_last  = 0.0f;
    };

    /// The edge of the band between `inside`, whose power gain is at least `floor`, and
    /// `outside`, whose is not, by 24 bisections of their geometric mean. A bisection that moves
    /// neither end is the last: every one after it would be the same.
    template <typename R>
    CATENAE_NOINLINE R scan_edge(span<const s_section<R>> sections, R inside, R outside, R floor) noexcept {
        for (int pass = 0; pass < k_scan_bisections; ++pass) {
            const R mid = std::sqrt(inside * outside);
            if (detail::scan_power(sections, detail::scan_point(mid)) >= floor) {
                if (!(mid > inside) && !(mid < inside)) {
                    break;
                }
                inside = mid;
            }
            else {
                if (!(mid > outside) && !(mid < outside)) {
                    break;
                }
                outside = mid;
            }
        }
        return inside;
    }

    /// The largest departure of the delay from the nominal over the walk's points that are in the
    /// band, DC and Nyquist among them, and at each edge of the band. The walk is the caller's,
    /// and the six pairs of tangents at `edges`, so that no one frame holds them and this loop.
    ///
    /// Where the largest gain is not settled the walk reads by the floor of the likely largest,
    /// compares every point's gain with it and keeps the band's edges unsought. At its end the
    /// floor is of the largest met, and the edges are sought by it. If no point that was in the
    /// band is under that floor, every point was judged as the settled floor judges it, and the
    /// answer is the settled walk's. Otherwise, or with more edges than are kept, or from the
    /// first gain that passes the likely largest by a 1,024th, on which the rest are read for the
    /// largest alone, the answer is none and the caller walks again.
    template <typename R>
    class scan_pass {
      public:
        CATENAE_ALWAYS_INLINE scan_pass(span<const s_section<R>> sections, scan_band<R>& band, R* edges) noexcept
        : m_sections(sections)
        , m_band(band)
        , m_edges(edges)
        , m_nominal(band.nominal)
        , m_likely(band.most)
        , m_most(band.most)
        , m_at_nyquist(band.at_nyquist)
        , m_floor(band.floor)
        , m_everywhere(band.everywhere)
        , m_watching(!band.everywhere && !band.settled)
        , m_was_in(band.everywhere || band.at_dc >= band.floor) {
            if (m_was_in) {
                m_least = m_everywhere ? m_least : band.at_dc;
                m_worst = apart(detail::scan_delay(m_sections, k_scan_dc<R>));
            }
        }

        /// The point at tangent x. False where the point has passed the likely largest gain by
        /// more than the pass can mend: the walk's other points are then read for their gain
        /// alone.
        CATENAE_ALWAYS_INLINE bool take(R x) noexcept {
            const response_point<R> at    = detail::scan_point(x);
            R                       delay = R{0};
            const bool              in    = m_everywhere ? whole(at, delay) : banded(at, delay);
            if (m_misled) {
                return false;
            }
            if (in) {
                const R d = apart(delay);
                m_worst   = d > m_worst ? d : m_worst;
            }
            if (in != m_was_in) {
                // Between DC and the first point the edge is sought from 2^-40 of that point up.
                const R below = m_seen ? m_before : x * static_cast<R>(k_scan_reach);
                edge_between(in ? x : below, in ? below : x);
            }
            m_before = x;
            m_was_in = in;
            m_seen   = true;
            return true;
        }

        /// Nyquist, and the edge between the last point and it, sought to 2^40 of that point.
        CATENAE_ALWAYS_INLINE void close() noexcept {
            const bool at_nyquist = m_everywhere || m_at_nyquist >= m_floor;
            if (at_nyquist) {
                const R d = apart(detail::scan_delay(m_sections, k_scan_nyquist<R>));
                m_worst   = d > m_worst ? d : m_worst;
                m_least   = m_everywhere || m_at_nyquist > m_least ? m_least : m_at_nyquist;
            }
            if (m_seen && at_nyquist != m_was_in) {
                const R above = m_before / static_cast<R>(k_scan_reach);
                edge_between(m_was_in ? m_before : above, m_was_in ? above : m_before);
            }
        }

        /// The largest gain met so far.
        CATENAE_ALWAYS_INLINE R most() const noexcept {
            return m_most;
        }

        /// The edges kept, at the floor the largest gain gives, and the deviation; 0, with the
        /// band asking for another pass, where this one's floor let in a point the largest
        /// gain's does not, or there were more edges than are kept.
        CATENAE_ALWAYS_INLINE R finish() noexcept {
            m_band.most = m_most;
            if (m_watching) {
                m_floor = static_cast<R>(0.4921875) * m_most;
                if (m_crowded || m_least < m_floor) {
                    m_band.again = true;
                    return R{0};
                }
            }
            for (std::size_t e = 0; e < m_kept; ++e) {
                at_edge(m_edges[2 * e], m_edges[2 * e + 1]);
            }
            return m_worst;
        }

      private:
        CATENAE_ALWAYS_INLINE R apart(R delay) const noexcept {
            return detail::response_magnitude(delay - m_nominal);
        }

        /// A point of a design that passes everywhere: its delay alone.
        CATENAE_ALWAYS_INLINE bool whole(response_point<R> at, R& delay) const noexcept {
            delay = detail::scan_delay(m_sections, at);
            return true;
        }

        /// A point of a design with a band: whether it is in it, and its delay where it is.
        /// Inside the band the next point most often is too, and both are read at once.
        CATENAE_ALWAYS_INLINE bool banded(response_point<R> at, R& delay) noexcept {
            R    power = R{0};
            bool in    = false;
            if (m_was_in) {
                const section_reading<R> both = detail::scan_read(m_sections, at);
                power                         = both.power;
                delay                         = both.delay;
                in                            = power >= m_floor;
            }
            else {
                power = detail::scan_power(m_sections, at);
                in    = power >= m_floor;
                if (in) {
                    delay = detail::scan_delay(m_sections, at);
                }
            }
            if (m_watching && power > m_most) {
                m_most = power;
                // A shortcut and no condition of its own: the walk that went on would be refused at
                // its end, by the point let in under the larger floor, or would be right.
                m_misled = power - m_likely > m_likely * static_cast<R>(k_scan_clear);
            }
            if (in) {
                m_least = power < m_least ? power : m_least;
            }
            return in;
        }

        CATENAE_ALWAYS_INLINE void at_edge(R inside, R outside) noexcept {
            const R edge = detail::scan_edge(m_sections, inside, outside, m_floor);
            const R d    = apart(detail::scan_delay(m_sections, detail::scan_point(edge)));
            m_worst      = d > m_worst ? d : m_worst;
        }

        /// An edge lies between the two: kept for the end of the pass, or found now where the
        /// floor is settled and no more are kept.
        CATENAE_ALWAYS_INLINE void edge_between(R inside, R outside) noexcept {
            if (m_kept < k_scan_edges) {
                m_edges[2 * m_kept]     = inside;
                m_edges[2 * m_kept + 1] = outside;
                ++m_kept;
            }
            else if (m_watching) {
                m_crowded = true;
            }
            else {
                at_edge(inside, outside);
            }
        }

        span<const s_section<R>> m_sections;
        scan_band<R>&            m_band;
        R*                       m_edges;
        R                        m_nominal;
        R                        m_likely;
        R                        m_most;
        R                        m_at_nyquist;
        R                        m_floor;
        bool                     m_everywhere;
        bool                     m_watching;
        bool                     m_was_in;
        bool                     m_seen    = false;
        bool                     m_misled  = false;
        bool                     m_crowded = false;
        std::size_t              m_kept    = 0;
        R                        m_before  = R{0};
        R                        m_worst   = R{0};
        R                        m_least   = std::numeric_limits<R>::max();
    };

    /// One pass of the walk over the band: the deviation, or 0 with `band.again` set where the
    /// pass was misled and the band's largest gain is now the walk's own.
    template <typename R>
    CATENAE_NOINLINE R scan_worst_over(span<const s_section<R>> sections, scan_walk& walk, scan_band<R>& band,
                                       R* edges) noexcept {
        scan_pass<R> pass(sections, band, edges);
        float        t = 0.0f;
        while (walk.next(t)) {
            if (!pass.take(static_cast<R>(t))) {
                R most = pass.most();
                while (walk.next(t)) {
                    const R here = detail::scan_power(sections, detail::scan_point(static_cast<R>(t)));
                    most         = here > most ? here : most;
                }
                band.most  = most;
                band.again = true;
                return R{0};
            }
        }
        pass.close();
        return pass.finish();
    }

    /// That departure, the runs' cursors in this frame, three bytes a run and seven runs a section,
    /// with the edges a walk keeps.
    /// The band's floor is first taken from the gain's likely largest; where the walk's answer is
    /// none the points are walked again by the floor of the largest, so the answer is the one a
    /// pass over every point for the largest would give.
    template <std::size_t N, typename R>
    CATENAE_NOINLINE R scan_worst_from(span<const s_section<R>> sections, const scan_marks* marks, scan_band<R>& band,
                                       float* heads) noexcept {
        std::array<std::uint8_t, 3 * k_scan_runs * N> runs;
        std::array<R, 2 * k_scan_edges>               edges;
        R                                             worst = R{0};
        for (int pass = 0; pass < 2; ++pass) {
            band.floor = band.everywhere ? R{0} : static_cast<R>(0.4921875) * band.most;
            band.again = false;
            scan_walk walk(marks, sections.size(), heads, runs.data());
            worst = detail::scan_worst_over(sections, walk, band, edges.data());
            if (!band.again) {
                break;
            }
            band.settled = true;
        }
        return worst;
    }

    /// The same, the runs' next points in this frame, a float a run: a frame of their own, since
    /// with the cursors eight sections' took one past 512 bytes.
    template <std::size_t N, typename R>
    CATENAE_NOINLINE R scan_worst(span<const s_section<R>> sections, const scan_marks* marks,
                                  scan_band<R>& band) noexcept {
        std::array<float, k_scan_runs * N> heads;
        return detail::scan_worst_from<N, R>(sections, marks, band, heads.data());
    }

    /// The latency of at most N sections: the delay at `reference`, and its largest departure
    /// over the band, or over every frequency where `everywhere`. The sections' marks are in
    /// this frame, 40 bytes a section.
    template <std::size_t N, typename R>
    CATENAE_NOINLINE stage_latency scanned_latency(span<const s_section<R>> sections, response_point<R> reference,
                                                   bool everywhere) noexcept {
        std::array<scan_marks, N> marks;
        detail::scan_mark(sections, marks.data());
        scan_band<R> band = {detail::scan_delay(sections, reference), R{0}, R{0}, R{0}, R{0}, everywhere, false, false};
        if (!everywhere) {
            detail::scan_likely_largest(sections, marks.data(), band);
        }
        const R worst = detail::scan_worst<N, R>(sections, marks.data(), band);
        return {static_cast<float>(band.nominal), static_cast<float>(worst)};
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_LATENCY_SCAN_H
