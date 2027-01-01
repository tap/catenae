/// @file rows_scan.h
/// @brief The latency of a caller's own sections, from the words their design holds: the designers'
/// scan over a band that has a floor, with a search between its points (a private header of the
/// compiled core).
//
// Copyright 2026 Timothy Place
//
// The points, the band's edges and the readings are latency_scan.h's. Two things differ, since a
// designer knows its sections and nobody knows a caller's.
//
// The band of a response with no stopband has a floor too, a power of 1e-12 of the largest. A zero
// that a format's rounding left beside the unit circle has a delay of millions of frames at a
// frequency the filter does not pass.
//
// And in a cascade the delay is sought between the points. The points stand where one section's
// response turns; of two sections together the largest departure can lie on the flank of a narrow
// one, where the nearest points are half its width apart. So wherever a point in the band departs
// further than its two neighbours, the departure is sought between them by golden section. What is
// found is stated only where it passes the points' own answer by more than a 32nd: a designer's
// cascades, whose answer is nearer than that, come back with the same bits. One section alone is
// read at the points, as its designer reads it.
//
// The largest gain is found by a walk of its own, so no walk is made twice and every floor is
// settled. Every function stays within the 512 bytes of stack a function of the core may take.

#ifndef CATENAE_SRC_ROWS_SCAN_H
#define CATENAE_SRC_ROWS_SCAN_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/compiler.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/latency_band.h"
#include "catenae/namespace.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "latency_scan.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The floor of a caller's band as a part of the largest power gain: half power less a
    /// sixty-fourth, as the designers', or, read everywhere, a gain of a millionth.
    template <typename R>
    inline constexpr R k_rows_passband = static_cast<R>(0.4921875);
    template <typename R>
    inline constexpr R k_rows_everywhere = static_cast<R>(1e-12);

    /// The steps of a search between two points: 16, and more, to 64, until its bracket is within a
    /// 32nd of the narrowest section's width, as none of a resonance wider than a thousandth of its
    /// corner needs. And by how much its answer must pass the points' own to be the one stated.
    inline constexpr int   k_rows_steps      = 16;
    inline constexpr int   k_rows_most_steps = 64;
    inline constexpr float k_rows_close      = 0.03125f;
    inline constexpr float k_rows_more       = 1.03125f;

    /// What the walk reads by, and the two answers it makes.
    template <typename R>
    struct rows_band {
        R nominal; ///< the delay at the reference
        R floor;   ///< the least power gain in the band
        R worst;   ///< the largest departure over the points and the edges
        R between; ///< the largest found between them
        R close;   ///< how near a search's bracket closes, as a part of the tangent
    };

    /// A point of the walk as a search keeps it: its tangent, and how far its delay departs from
    /// the nominal, below 0 where it is out of the band.
    template <typename R>
    struct rows_point {
        R x;
        R apart;
    };

    /// How far the delay at a tangent departs from the nominal, below 0 where it is out of the band.
    template <typename R>
    CATENAE_NOINLINE R rows_apart(span<const s_section<R>> sections, R x, const rows_band<R>& band) noexcept {
        const section_reading<R> here = detail::scan_read(sections, detail::scan_point(x));
        return here.power >= band.floor ? detail::response_magnitude(here.delay - band.nominal) : R{-1};
    }

    /// The largest of `read(x)` met by a golden section between `low` and `high`, about a point
    /// where it is larger than at either, in the tangent's logarithm.
    template <typename R, typename Read>
    CATENAE_NOINLINE R rows_between(const Read& read, R low, rows_point<R> middle, R high, R close) noexcept {
        constexpr R k_part = static_cast<R>(0.381966011250105); // 1 less the golden ratio's inverse
        for (int step = 0; step < k_rows_steps || (step < k_rows_most_steps && high - low > close * middle.x); ++step) {
            // The wider side is cut, at the golden part of its own width, as a ratio.
            const bool up = high * low > middle.x * middle.x;
            const R    to = up ? high : low;
            const R    x  = middle.x + k_part * (to - middle.x);
            if (!(x > low) || !(x < high)) {
                break;
            }
            const rows_point<R> here = {x, read(x)};
            if (here.apart > middle.apart) {
                (up ? low : high) = middle.x;
                middle            = here;
            }
            else {
                (up ? high : low) = x;
            }
        }
        return middle.apart;
    }

    /// The largest power gain over DC, Nyquist and every point of the walk.
    template <typename R>
    CATENAE_NOINLINE R rows_largest(span<const s_section<R>> sections, scan_walk& walk) noexcept {
        const R at_dc      = detail::scan_power(sections, k_scan_dc<R>);
        const R at_nyquist = detail::scan_power(sections, k_scan_nyquist<R>);
        R       most       = at_dc > at_nyquist ? at_dc : at_nyquist;
        float   t          = 0.0f;
        while (walk.next(t)) {
            const R here = detail::scan_power(sections, detail::scan_point(static_cast<R>(t)));
            most         = here > most ? here : most;
        }
        return most;
    }

    /// The edge between two points, one in the band and one not, into the band's largest departure.
    template <typename R>
    CATENAE_NOINLINE void rows_edge(span<const s_section<R>> sections, R inside, R outside,
                                    rows_band<R>& band) noexcept {
        const R edge = detail::scan_edge(sections, inside, outside, band.floor);
        const R here =
            detail::response_magnitude(detail::scan_delay(sections, detail::scan_point(edge)) - band.nominal);
        band.worst = here > band.worst ? here : band.worst;
    }

    /// DC or Nyquist, as a point of the walk.
    template <typename R>
    CATENAE_NOINLINE rows_point<R> rows_end(span<const s_section<R>> sections, response_point<R> at, R x,
                                            const rows_band<R>& band) noexcept {
        if (!(detail::scan_power(sections, at) >= band.floor)) {
            return {x, R{-1}};
        }
        return {x, detail::response_magnitude(detail::scan_delay(sections, at) - band.nominal)};
    }

    /// Between three points of the walk whose middle one departs at least as far as its neighbours,
    /// where it is near the largest met: the search's answer, kept if it is larger.
    template <typename R>
    CATENAE_NOINLINE void rows_peak(span<const s_section<R>> sections, const rows_point<R>& before,
                                    const rows_point<R>& middle, const rows_point<R>& after,
                                    rows_band<R>& band) noexcept {
        if (before.x > R{0} && middle.apart >= before.apart && middle.apart >= after.apart
            && middle.apart > static_cast<R>(0.5) * band.worst) {
            const auto read  = [&sections, &band](R x) noexcept { return detail::rows_apart(sections, x, band); };
            const R    found = detail::rows_between(read, before.x, middle, after.x, band.close);
            band.between     = found > band.between ? found : band.between;
        }
    }

    /// The largest departures over the walk's points, in ascending order: each point's, each edge's
    /// and, about a point that departs further than both its neighbours, between them.
    template <typename R>
    CATENAE_NOINLINE void rows_worst(span<const s_section<R>> sections, scan_walk& walk, rows_band<R>& band) noexcept {
        rows_point<R> last = detail::rows_end(sections, k_scan_dc<R>, R{0}, band);
        band.worst         = last.apart > R{0} ? last.apart : R{0};
        rows_point<R> before{R{0}, R{-1}};
        bool          more = true;
        bool          seen = false;
        while (more) {
            float t = 0.0f;
            more    = walk.next(t);
            if (!more && !seen) {
                break;
            }
            // Nyquist stands 40 octaves past the last point, as DC does below the first.
            const R             x    = more ? static_cast<R>(t) : last.x / static_cast<R>(k_scan_reach);
            const rows_point<R> here = more ? rows_point<R>{x, detail::rows_apart(sections, x, band)}
                                            : detail::rows_end(sections, k_scan_nyquist<R>, x, band);
            if (!seen) {
                last.x = x * static_cast<R>(k_scan_reach);
            }
            band.worst    = here.apart > band.worst ? here.apart : band.worst;
            const bool in = here.apart >= R{0};
            if (in != (last.apart >= R{0})) {
                detail::rows_edge(sections, in ? here.x : last.x, in ? last.x : here.x, band);
            }
            if (sections.size() > 1) {
                detail::rows_peak(sections, before, last, here, band);
            }
            before = last;
            last   = here;
            seen   = true;
        }
    }

    /// The two walks, the runs' cursors in this frame.
    template <std::size_t N, typename R>
    CATENAE_NOINLINE void rows_walks(span<const s_section<R>> sections, const scan_marks* marks, float* heads,
                                     R fraction, rows_band<R>& band) noexcept {
        std::array<std::uint8_t, 3 * k_scan_runs * N> runs;
        {
            scan_walk walk(marks, sections.size(), heads, runs.data());
            band.floor = fraction * detail::rows_largest(sections, walk);
        }
        scan_walk walk(marks, sections.size(), heads, runs.data());
        detail::rows_worst(sections, walk, band);
    }

    /// The same, the runs' next points in this frame.
    template <std::size_t N, typename R>
    CATENAE_NOINLINE void rows_walked(span<const s_section<R>> sections, const scan_marks* marks, R fraction,
                                      rows_band<R>& band) noexcept {
        std::array<float, k_scan_runs * N> heads;
        detail::rows_walks<N, R>(sections, marks, heads.data(), fraction, band);
    }

    /// The power of two a numerator's three words are taken by before they are read: 0 where the
    /// largest magnitude is from 1 / `plain` to `plain`, or where all are 0, and otherwise the one
    /// that puts it between 2 and 4, or as near as a normal number goes.
    template <typename R>
    CATENAE_NOINLINE int rows_level(R a, R b, R c, R plain) noexcept {
        R most = detail::response_magnitude(a);
        for (const R m : {detail::response_magnitude(b), detail::response_magnitude(c)}) {
            most = m > most ? m : most;
        }
        if (!(most > R{0}) || (most <= plain && most * plain >= R{1})) {
            return 0;
        }
        int exponent = 0;
        static_cast<void>(std::frexp(most, &exponent));
        const int up = 2 - exponent;
        return up < std::numeric_limits<R>::max_exponent ? up : std::numeric_limits<R>::max_exponent - 1;
    }

    /// A 32nd of the width of the narrowest section, as a part of its corner.
    inline float rows_closeness(const scan_marks* marks, std::size_t count) noexcept {
        float least = 1.0f;
        for (std::size_t s = 0; s < count; ++s) {
            least = marks[s].width < least ? marks[s].width : least;
        }
        return least * k_rows_close;
    }

    /// The latency of at most N of a caller's sections: the delay at `reference`, and its largest
    /// departure where the power gain is at least `fraction` of the largest.
    template <std::size_t N, typename R>
    CATENAE_NOINLINE stage_latency rows_scanned(span<const s_section<R>> sections, response_point<R> reference,
                                                R fraction) noexcept {
        std::array<scan_marks, N> marks;
        detail::scan_mark(sections, marks.data());
        rows_band<R> band = {detail::scan_delay(sections, reference), R{0}, R{0}, R{0},
                             static_cast<R>(detail::rows_closeness(marks.data(), sections.size()))};
        detail::rows_walked<N, R>(sections, marks.data(), fraction, band);
        const R worst = band.between > band.worst * static_cast<R>(k_rows_more) ? band.between : band.worst;
        return {static_cast<float>(band.nominal), static_cast<float>(worst)};
    }

    // --- The peaks of a cascade's partials -------------------------------------------------------

    /// By how much a partial cascade's peak over the walk must pass the one given to replace it, and
    /// the part of the largest power met from which a point that stands over its neighbours is
    /// searched about: between two points the gain can rise past it.
    inline constexpr double k_rows_peak_more  = 1.0009765625; // 1 + 2^-10
    inline constexpr double k_rows_peak_about = 0.25;

    /// The largest power gain of sections 0 to s met by the walk, for each s, and its last two points.
    struct rows_tops {
        std::array<double, 8> most{};
        std::array<double, 8> before{};
        std::array<double, 8> last{};
        double                before_x = 0.0;
        double                last_x   = 0.0;
        double                close    = 0.0; ///< how near a search's bracket closes
    };

    /// The power gain of each partial cascade at a point.
    inline void rows_partial_powers(span<const s_section<double>> sections, response_point<double> at,
                                    std::array<double, 8>& out) noexcept {
        const response_terms<double> terms = detail::response_terms_of(at);
        double                       power = 1.0;
        for (std::size_t s = 0; s < sections.size(); ++s) {
            power *= detail::section_power(sections[s], terms);
            out[s] = power;
        }
    }

    /// A point of the walk into the tops: for each partial cascade whose last point stands over the
    /// one before it and this one, near its largest, the top between them.
    CATENAE_NOINLINE inline void rows_top(span<const s_section<double>> sections, double x,
                                          const std::array<double, 8>& here, rows_tops& tops) noexcept {
        for (std::size_t s = 0; s < sections.size(); ++s) {
            tops.most[s] = here[s] > tops.most[s] ? here[s] : tops.most[s];
            if (tops.before_x > 0.0 && tops.last[s] >= tops.before[s] && tops.last[s] >= here[s]
                && tops.last[s] > k_rows_peak_about * tops.most[s]) {
                const span<const s_section<double>> partial(sections.data(), s + 1);
                const auto                          read = [&partial](double t) noexcept {
                    return detail::scan_power(partial, detail::scan_point(t));
                };
                const double top = detail::rows_between(read, tops.before_x,
                                                        rows_point<double>{tops.last_x, tops.last[s]}, x, tops.close);
                tops.most[s]     = top > tops.most[s] ? top : tops.most[s];
            }
        }
        tops.before   = tops.last;
        tops.last     = here;
        tops.before_x = tops.last_x;
        tops.last_x   = x;
    }

    /// The tops over DC, every point of the walk and Nyquist, in this frame, and the peaks raised by
    /// them.
    CATENAE_NOINLINE inline void rows_walk_tops(span<const s_section<double>> sections, scan_walk& walk, double close,
                                                span<double> peaks) noexcept {
        rows_tops             tops;
        std::array<double, 8> here{};
        tops.close = close;
        detail::rows_partial_powers(sections, k_scan_nyquist<double>, tops.most);
        detail::rows_partial_powers(sections, k_scan_dc<double>, here);
        detail::rows_top(sections, 0.0, here, tops);
        float t = 0.0f;
        while (walk.next(t)) {
            const auto x = static_cast<double>(t);
            if (!(tops.last_x > 0.0)) {
                tops.last_x = x * static_cast<double>(k_scan_reach); // where DC stands, as in the delay's walk
            }
            detail::rows_partial_powers(sections, detail::scan_point(x), here);
            detail::rows_top(sections, x, here, tops);
        }
        detail::rows_partial_powers(sections, k_scan_nyquist<double>, here);
        detail::rows_top(sections, tops.last_x / static_cast<double>(k_scan_reach), here, tops);
        for (std::size_t s = 0; s < sections.size(); ++s) {
            const double top = std::sqrt(tops.most[s]);
            peaks[s]         = top > peaks[s] * k_rows_peak_more ? top : peaks[s];
        }
    }

    /// The walk and its runs' cursors in this frame, and the peaks raised by it.
    template <std::size_t N>
    CATENAE_NOINLINE void rows_raised(span<const s_section<double>> sections, const scan_marks* marks, float* heads,
                                      span<double> peaks) noexcept {
        std::array<std::uint8_t, 3 * k_scan_runs * N> runs;
        scan_walk                                     walk(marks, sections.size(), heads, runs.data());
        const auto close = static_cast<double>(detail::rows_closeness(marks, sections.size()));
        detail::rows_walk_tops(sections, walk, close, peaks);
    }

    /// The same, the runs' next points in this frame.
    template <std::size_t N>
    CATENAE_NOINLINE void rows_raised(span<const s_section<double>> sections, const scan_marks* marks,
                                      span<double> peaks) noexcept {
        std::array<float, k_scan_runs * N> heads;
        detail::rows_raised<N>(sections, marks, heads.data(), peaks);
    }

    /// The peak magnitude of each partial cascade of at most N sections, sections 0 to s, raised
    /// where the walk finds a larger one: the walk is about every real pole's own corner too, where a
    /// resonance stands that a uniform scan passes over.
    template <std::size_t N>
    CATENAE_NOINLINE void rows_peaks(span<const s_section<double>> sections, span<double> peaks) noexcept {
        std::array<scan_marks, N> marks;
        detail::scan_mark(sections, marks.data());
        detail::rows_raised<N>(sections, marks.data(), peaks);
    }

    /// The fraction a band is read down to.
    template <typename R>
    constexpr R rows_fraction(latency_band band) noexcept {
        return band == latency_band::everywhere ? k_rows_everywhere<R> : k_rows_passband<R>;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_ROWS_SCAN_H
