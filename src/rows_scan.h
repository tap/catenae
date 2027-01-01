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

    /// The steps of a search between two points, and by how much its answer must pass the points'
    /// own to be the one stated.
    inline constexpr int   k_rows_steps = 16;
    inline constexpr float k_rows_more  = 1.03125f;

    /// What the walk reads by, and the two answers it makes.
    template <typename R>
    struct rows_band {
        R nominal; ///< the delay at the reference
        R floor;   ///< the least power gain in the band
        R worst;   ///< the largest departure over the points and the edges
        R between; ///< the largest found between them
    };

    /// A point of the walk as a search keeps it: its tangent, and how far its delay departs from
    /// the nominal, below 0 where it is out of the band.
    template <typename R>
    struct rows_point {
        R x;
        R apart;
    };

    template <typename R>
    CATENAE_NOINLINE R rows_apart(span<const s_section<R>> sections, R x, const rows_band<R>& band) noexcept {
        const section_reading<R> here = detail::scan_read(sections, detail::scan_point(x));
        return here.power >= band.floor ? detail::response_magnitude(here.delay - band.nominal) : R{-1};
    }

    /// The largest departure met by a golden section between `low` and `high`, about a point of
    /// the band that departs further than either, in the tangent's logarithm.
    template <typename R>
    CATENAE_NOINLINE R rows_between(span<const s_section<R>> sections, R low, rows_point<R> middle, R high,
                                    const rows_band<R>& band) noexcept {
        constexpr R k_part = static_cast<R>(0.381966011250105); // 1 less the golden ratio's inverse
        for (int step = 0; step < k_rows_steps; ++step) {
            // The wider side is cut, at the golden part of its own width, as a ratio.
            const bool up = high * low > middle.x * middle.x;
            const R    to = up ? high : low;
            const R    x  = middle.x + k_part * (to - middle.x);
            if (!(x > low) || !(x < high)) {
                break;
            }
            const rows_point<R> here = {x, detail::rows_apart(sections, x, band)};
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
            const R found = detail::rows_between(sections, before.x, middle, after.x, band);
            band.between  = found > band.between ? found : band.between;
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

    /// The latency of at most N of a caller's sections: the delay at `reference`, and its largest
    /// departure where the power gain is at least `fraction` of the largest.
    template <std::size_t N, typename R>
    CATENAE_NOINLINE stage_latency rows_scanned(span<const s_section<R>> sections, response_point<R> reference,
                                                R fraction) noexcept {
        std::array<scan_marks, N> marks;
        detail::scan_mark(sections, marks.data());
        rows_band<R> band = {detail::scan_delay(sections, reference), R{0}, R{0}, R{0}};
        detail::rows_walked<N, R>(sections, marks.data(), fraction, band);
        const R worst = band.between > band.worst * static_cast<R>(k_rows_more) ? band.between : band.worst;
        return {static_cast<float>(band.nominal), static_cast<float>(worst)};
    }

    /// The fraction a band is read down to.
    template <typename R>
    constexpr R rows_fraction(latency_band band) noexcept {
        return band == latency_band::everywhere ? k_rows_everywhere<R> : k_rows_passband<R>;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_ROWS_SCAN_H
