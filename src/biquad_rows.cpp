/// @file biquad_rows.cpp
/// @brief A caller's own sections: what is refused of them, and the latency and the slowest decay of
/// the rows a design holds, in double (design-time arithmetic, compiled once).
//
// Copyright 2026 Timothy Place

#include "catenae/biquad_rows.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "catenae/biquad_design.h"
#include "catenae/compiler.h"
#include "catenae/detail/response_kernel.h"
#include "catenae/detail/stated_bound.h"
#include "catenae/expected.h"
#include "catenae/latency_band.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "rows_scan.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        constexpr double k_rows_pi = 3.141592653589793238462643383279502884;

        /// The most sections a design holds.
        constexpr std::size_t k_rows_held = 8;

        /// The part under the format's lowest frequency a corner may stand, a 1,024th: a design at
        /// exactly that frequency has its corner within the rows' rounding of it.
        constexpr double k_corner_room = 0.9990234375;

        /// The largest magnitude of a numerator read as it is, and its reciprocal: eight sections'
        /// powers then multiply inside what a double holds.
        constexpr double k_plain_numerator = 4294967296.0; // 2^32

        bool is_finite_word(double x) noexcept {
            return x <= std::numeric_limits<double>::max() && x >= -std::numeric_limits<double>::max();
        }

        bool is_zero(double x) noexcept {
            return !(x > 0.0) && !(x < 0.0);
        }

        bool has_pole(const biquad_row<double>& c) noexcept {
            return !is_zero(c[3]) || !is_zero(c[4]);
        }

        /// Whether a row passes its input, exactly {1, 0, 0, 0, 0}.
        bool idle(const biquad_row<double>& c) noexcept {
            return is_zero(c[0] - 1.0) && is_zero(c[1]) && is_zero(c[2]) && !has_pole(c);
        }

        /// Whether a row's poles stand within the format's frequencies: their corner, as the tangent
        /// of pi f, the root of (1 + a1 + a2) / (1 - a1 + a2), is from `least` to its reciprocal. For
        /// a complex pair that is its corner, and for two real poles the geometric mean of theirs (for
        /// one, of its own and a quarter of the rate): what the rounding of a1 and a2 moves is that
        /// quotient.
        bool within(const biquad_row<double>& c, double least) noexcept {
            if (!has_pole(c)) {
                return true;
            }
            const double corner =
                std::sqrt(detail::response_sum3(1.0, c[3], c[4]) / detail::response_sum3(1.0, -c[3], c[4]));
            return corner >= least && corner * least <= 1.0;
        }

        /// 1 less the radius of the row's slower pole, from sums that cancel nothing: a complex
        /// pair's from a2, a real pole's from 1 + a1 + a2 toward z = 1 and 1 - a1 + a2 toward
        /// z = -1, each sum with what its additions rounded away. 1 where the row has no pole.
        CATENAE_NOINLINE double pole_margin(const biquad_row<double>& c) noexcept {
            if (!has_pole(c)) {
                return 1.0;
            }
            const double a1   = c[3];
            const double a2   = c[4];
            const double disc = 0.25 * a1 * a1 - a2;
            if (disc < 0.0) {
                return -std::expm1(0.5 * std::log1p(a2 - 1.0)); // 1 - sqrt(a2)
            }
            const double root = 2.0 * std::sqrt(disc);
            const double up   = 2.0 * detail::response_sum3(1.0, a1, a2) / ((2.0 + a1) + root); // 1 - the pole nearer 1
            const double down =
                2.0 * detail::response_sum3(1.0, -a1, a2) / ((2.0 - a1) + root); // 1 + the one nearer -1
            const double least = up < down ? up : down;
            return least < 1.0 ? least : 1.0;
        }

        /// The largest magnitude of a row's numerator.
        double largest_of_numerator(const biquad_row<double>& c) noexcept {
            double largest = 0.0;
            for (std::size_t j = 0; j < 3; ++j) {
                const double size = detail::response_magnitude(c[j]);
                largest           = size > largest ? size : largest;
            }
            return largest;
        }

        /// Whether a row's numerator is zeros.
        bool passes_nothing(const biquad_row<double>& c) noexcept {
            return is_zero(c[0]) && is_zero(c[1]) && is_zero(c[2]);
        }

        /// b - a c, rounded once: the product in two parts, each factor split in halves whose products are
        /// exact (T. J. Dekker, "A floating-point technique for extending the available precision", Numerische
        /// Mathematik 18, 1971). The factors are under 1e50 and 2.
        double difference_of(double b, double a, double c) noexcept {
            constexpr double k_split = 134217729.0; // 2^27 + 1
            const double     at      = k_split * a;
            const double     ct      = k_split * c;
            const double     ah      = at - (at - a);
            const double     ch      = ct - (ct - c);
            const double     al      = a - ah;
            const double     cl      = c - ch;
            const double     product = a * c;
            const double     left    = ((ah * ch - product) + ah * cl + al * ch) + al * cl;
            return detail::response_sum3(b, -product, -left);
        }

        /// A numerator times a power of two.
        void scale_numerator(biquad_row<double>& row, int level) noexcept {
            for (std::size_t j = 0; j < 3; ++j) {
                row[j] = std::ldexp(row[j], level);
            }
        }

        /// A row as the kernel reads it. Out of line: where double is software its temporaries would be
        /// in the frame that holds the eight sections.
        CATENAE_NOINLINE void convert_section(const biquad_row<double>& row, s_section<double>& out) noexcept {
            out = detail::section_of<double, double>(row);
        }

        /// That row with its numerator a power of two nearer 1 where it is far from it: the band and
        /// the delay are of the numerator's shape and not of its level, and the square of a level past
        /// a double's range is none. Out of line as that is.
        CATENAE_NOINLINE void read_section(const biquad_row<double>& row, s_section<double>& out) noexcept {
            biquad_row<double> shaped = row;
            scale_numerator(shaped, detail::rows_level(row[0], row[1], row[2], k_plain_numerator));
            convert_section(shaped, out);
        }

        /// The peaks of a cascade's partials, each raised to what the walk finds where that is larger.
        CATENAE_NOINLINE void raise_peaks(span<const biquad_row<double>> rows, span<double> peaks) noexcept {
            std::array<s_section<double>, k_rows_held> sections;
            for (std::size_t s = 0; s < rows.size(); ++s) {
                convert_section(rows[s], sections[s]);
            }
            detail::rows_peaks<k_rows_held>(span<const s_section<double>>(sections.data(), rows.size()), peaks);
        }

    } // namespace

    expected<std::size_t, status> biquad_rows_checked(span<const biquad_row<double>> rows,
                                                      const biquad_rows_asked&       asked) noexcept {
        bool numbers = asked.stated ? detail::finite_number(asked.latency.nominal)
                                          && detail::finite_number(asked.latency.deviation)
                                    : is_finite_word(asked.reference) && detail::names_a_band(asked.band);
        for (const biquad_row<double>& row : rows) {
            numbers = numbers && detail::finite_row(row);
        }
        if (!numbers) {
            return unexpected(status::invalid_argument);
        }
        bool         inside = asked.stated ? detail::stated_bound_ok(asked.latency.deviation)
                                           : asked.reference >= 0.0 && asked.reference <= 0.5;
        const double least  = std::tan(k_rows_pi * asked.lowest) * k_corner_room;
        for (const biquad_row<double>& row : rows) {
            inside = inside && detail::stable_row(row) && within(row, least);
        }
        if (!inside) {
            return unexpected(status::out_of_range);
        }
        std::size_t active = rows.size();
        while (active > 1 && idle(rows[active - 1])) {
            --active;
        }
        return active;
    }

    stage_latency biquad_rows_latency(span<const biquad_row<double>> held, const biquad_rows_asked& asked) noexcept {
        if (asked.stated) {
            return {asked.latency.nominal, detail::stated_bound(asked.latency.deviation)};
        }
        std::array<s_section<double>, k_rows_held> sections;
        const std::size_t                          count = held.size() < k_rows_held ? held.size() : k_rows_held;
        for (std::size_t s = 0; s < count; ++s) {
            read_section(held[s], sections[s]);
        }
        return detail::rows_scanned<k_rows_held, double>(span<const s_section<double>>(sections.data(), count),
                                                         detail::response_point_of(asked.reference),
                                                         detail::rows_fraction<double>(asked.band));
    }

    std::size_t slowest_pole_frames(span<const biquad_row<double>> held, double nepers) noexcept {
        double least = 1.0;
        for (const biquad_row<double>& c : held) {
            const double margin = pole_margin(c);
            least               = margin < least ? margin : least;
        }
        if (!(least < 1.0)) {
            return 0;
        }
        const double      frames = nepers / -std::log1p(-least);
        const std::size_t most   = std::numeric_limits<std::size_t>::max();
        // Half the range, as the search's own count is saturated.
        return frames < static_cast<double>(most / 2) ? static_cast<std::size_t>(frames) + 1 : most;
    }

    double rows_linf_scale(span<biquad_row<double>> sections) noexcept {
        // A numerator far from 1 is read a power of two nearer it, as for the latency: the sections
        // but the last are scaled anyway, and the last is given what was taken.
        int taken = 0;
        for (biquad_row<double>& row : sections) {
            const int level = detail::rows_level(row[0], row[1], row[2], k_plain_numerator);
            scale_numerator(row, level);
            taken -= level;
        }
        std::array<double, k_rows_held> peaks{};
        const span<double>              found(peaks.data(), sections.size());
        detail::cascade_partial_peaks(span<const biquad_row<double>>(sections.data(), sections.size()), found);
        raise_peaks(span<const biquad_row<double>>(sections.data(), sections.size()), found);
        detail::scale_to_peaks(sections, span<const double>(peaks.data(), sections.size()));
        scale_numerator(sections[sections.size() - 1], taken);
        return std::ldexp(found[sections.size() - 1], taken);
    }

    bool rows_numerators_ok(span<const biquad_row<double>> given, span<const biquad_row<double>> held) noexcept {
        bool ok = true;
        for (std::size_t s = 0; s < held.size(); ++s) {
            ok = ok && (!passes_nothing(held[s]) || passes_nothing(given[s]));
        }
        return ok;
    }

    bool rows_joints_ok(span<const biquad_row<double>> held) noexcept {
        std::array<double, k_rows_held> peaks{};
        raise_peaks(held, span<double>(peaks.data(), held.size()));
        bool ok = true;
        for (std::size_t s = 0; s < held.size(); ++s) {
            ok = ok && peaks[s] < k_fixed_gain_limit;
        }
        return ok;
    }

    bool rows_products_ok(span<const biquad_row<double>> held) noexcept {
        // The searches keep a power of the cascade's matrix with its largest element at 1, and lose
        // the slowest pole's own block where that falls under 1e-154, whose square is 0. Beside what
        // a numerator gives it, a section multiplies the largest element by at most the frames times
        // the lesser of the frames and one over its angle: under 1e14 at the longest tail and the
        // lowest corner, so under 1e98 for the seven after the first.
        constexpr double k_most = 1e50;
        double           room   = k_most;
        for (const biquad_row<double>& c : held) {
            const double largest = largest_of_numerator(c);
            room /= largest > 1.0 ? largest : 1.0;
        }
        return room > 1.0;
    }

    bool rows_loud(span<const biquad_row<double>> held) noexcept {
        constexpr double k_plain = 1024.0;
        double           running = 1.0;
        double           most    = 1.0;
        for (std::size_t s = 1; s < held.size(); ++s) {
            running = (running > 1.0 ? running : 1.0) * largest_of_numerator(held[s]);
            most    = running > most ? running : most;
        }
        return most > k_plain;
    }

    std::array<double, 2> rows_coupling(const biquad_row<double>& c) noexcept {
        return {difference_of(c[1], c[3], c[0]), difference_of(c[2], c[4], c[0])};
    }

} // namespace detail


CATENAE_END_NAMESPACE
