/// @file bands.h
/// @brief Band centres: a list of N of them, each band with a Q, and what makes one.
///
/// One list says "N bands from A to B" to whatever divides a signal by frequency. A filter bank puts
/// a band-pass at each centre, and a crossover divides at the geometric means of neighbouring
/// centres, `crossover_frequencies(list)`. A list is numbers only, no stage. It is in hertz, since a
/// standard's centres are hertz whatever the rate, so one constant list serves every rate; a design
/// takes cycles per sample, so `at_rate<S>(list, rate)` converts one for a stage in the format S.
/// The unit is in the type, and a list in the one where the other is asked for does not compile.
///
/// `standard_bands<N>(low, high)` gives the exact base-10 centres of IEC 61260-1, 1000 times
/// 10^(n/10) Hz for a third-octave series and 1000 times 10^(3n/10) for an octave one, between two
/// nominal labels, the rounded numbers bands are named by: `standard_bands<10>(31.5, 16000.0)` is a
/// graphic equaliser's ten octaves, 31.62 to 15848.93 Hz, and `standard_bands<31>(20.0, 20000.0)`
/// the 31 third-octaves. The labels are the preferred frequencies of ISO 266, 1, 1.25, 1.6, 2, 2.5,
/// 3.15, 4, 5, 6.3 and 8 and their multiples by ten, and none is more than 0.96 % from its centre.
/// `spaced_bands<N>(low, high)` spaces any count log-evenly through exactly the two numbers given,
/// and `explicit_bands` takes the caller's own. A maker gives each band the Q its spacing implies,
/// its centre over the width between its edges, 1.42 for octaves and 4.33 for third-octaves;
/// `with_q()` sets another, and a crossover reads none.
///
/// Every maker is a constant expression, and works in the list's own type with no maths library: a
/// list that is a constant is in ROM, and one made at run time in `float` runs no `double`
/// operation. The caller is assumed to fill a list written by hand as a maker would, its centres
/// ascending and above 0.
///
/// | Contract                      |                                                                               |
/// |-------------------------------|-------------------------------------------------------------------------------|
/// | `bands<R, N>`                 | N centres in hertz, ascending, each band's Q beside them, in float or double  |
/// | `normalized_bands<R, N>`      | the same in cycles per sample, a type of its own                              |
/// | `standard_bands<N>(low, high)`| the exact base-10 centres between two labels, of octaves or third-octaves     |
/// | `spaced_bands<N>(low, high)`  | N centres log-evenly, the first `low` and the last `high`, to the bit         |
/// | `explicit_bands(centres[, q])`| the caller's own, each Q the spacing's or as given                            |
/// | `at_rate<S>(list, rate)`      | hertz to cycles per sample, within the corners a section in S is designed at  |
/// | `crossover_frequencies(list)` | the N - 1 geometric means of neighbouring centres, in the list's unit         |
/// | `band_edges(list)`            | those and an outer edge at each end, N + 1, in the list's unit                |
/// | Rejects                       | `invalid_argument`, and `out_of_range` for a centre no section in S is at     |
/// | Labels                        | exact, from 1 Hz to 100 kHz, two bands or more: 31.5 and 63, not 32 or 64     |
/// | Limits                        | a spaced list's centres drift between its ends: 34.6 last places at 64 bands  |
///
/// Its requirements, @reqref{CAT-BANDS-001} to @reqref{CAT-BANDS-013}, are in
/// `requirements/bands.sdoc`, its limit @reqref{CAT-BANDS-006}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_BANDS_H
#define CATENAE_BANDS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/expected.h"
#include "catenae/frequency.h"
#include "catenae/namespace.h"
#include "catenae/svf_design.h"

CATENAE_BEGIN_NAMESPACE


/// What a list's centres count.
enum class band_unit : std::uint8_t {
    hertz,             ///< what a maker gives
    cycles_per_sample, ///< what a design is made from
};


/// N bands: their centres, ascending, and a Q for each, in `float` or `double`. An aggregate, so a
/// constant is in ROM; a maker gives one checked, and one written by hand is its author's.
template <typename R, std::size_t N, band_unit Unit>
struct band_list {
    static_assert(std::is_same<R, float>::value || std::is_same<R, double>::value,
                  "catenae: a band list is in float or double: write its ends 31.5f or 31.5, not 32");
    static_assert(N >= 1, "catenae: a band list has at least one band");

    using real                        = R;    ///< the type its numbers are in
    static constexpr std::size_t size = N;    ///< how many bands
    static constexpr band_unit   unit = Unit; ///< what its centres count

    std::array<R, N> centre; ///< each band's centre, ascending
    std::array<R, N> q;      ///< each band's centre over its width

    /// A copy with this Q in every band.
    constexpr band_list with_q(R value) const noexcept {
        band_list copy = *this;
        for (std::size_t b = 0; b < N; ++b) {
            copy.q[b] = value;
        }
        return copy;
    }

    /// A copy with this Q in band `band`, which is below N.
    constexpr band_list with_q(std::size_t band, R value) const noexcept {
        check_audit(band < N, check::index_out_of_range);
        band_list copy = *this;
        copy.q[band]   = value;
        return copy;
    }
};


/// A list in hertz: what a maker gives.
template <typename R, std::size_t N>
using bands = band_list<R, N, band_unit::hertz>;

/// A list in cycles per sample: what `at_rate()` gives and a design is made from.
template <typename R, std::size_t N>
using normalized_bands = band_list<R, N, band_unit::cycles_per_sample>;


namespace detail {

    /// T, where an argument must not decide it: a maker's second end is the first one's type.
    template <typename T>
    struct band_end {
        using type = T; ///< T
    };

    /// Whether x is a number above 0 and no infinity.
    template <typename R>
    constexpr bool is_band_number(R x) noexcept {
        return x > R{0} && x <= std::numeric_limits<R>::max();
    }

    // --- Roots, in constant expressions and in R alone ------------------------------------------

    /// The square root of x, a number above 0, by Newton's iteration from above, which halves until
    /// it is near and then falls to the root in a few steps; so it takes at most the 537 halvings to
    /// the root of a double's smallest number, or the 512 from its largest, and a few.
    template <typename R>
    constexpr R band_root(R x) noexcept {
        R y = x > R{1} ? x : R{1};
        for (int i = 0; i < 600; ++i) {
            const R    next = y - (y - x / y) / R{2};
            const bool fell = next < y;
            y               = next;
            if (!fell) {
                break;
            }
        }
        return y;
    }

    /// r to the power n, by squaring.
    template <typename R>
    constexpr R band_power(R r, std::size_t n) noexcept {
        R out = R{1};
        for (R square = r; n != 0; n /= 2) {
            if (n % 2 != 0) {
                out *= square;
            }
            if (n > 1) {
                square *= square;
            }
        }
        return out;
    }

    /// 2^60, and what is above it is taken apart before it is multiplied: so no product here passes
    /// a float.
    template <typename R>
    inline constexpr R k_band_large = R{1152921504606846976};

    /// The n-th root of rho, which is 1 or above, n at least 1: Newton's iteration from rho to the
    /// power 1/2^j, 2^j the largest power of two within n, which square roots give and which is not
    /// below the root; so the n - 1 factors of an iteration's product stay below rho squared.
    template <typename R>
    constexpr R band_nth_root(R rho, std::size_t n) noexcept {
        if (n == 1) {
            return rho;
        }
        const bool is_large = rho > k_band_large<R>;
        const R    base     = is_large ? band_root(rho) : rho;
        const R    count    = static_cast<R>(n);
        R          r        = base;
        for (std::size_t m = n; m > 1; m /= 2) {
            r = band_root(r);
        }
        for (int i = 0; i < 400; ++i) {
            const R    next = r - (r - base / band_power(r, n - 1)) / count;
            const bool fell = next < r;
            r               = next;
            if (!fell) {
                break;
            }
        }
        return is_large ? r * r : r;
    }

    /// The geometric mean of two numbers above 0, the lesser first.
    template <typename R>
    constexpr R band_mean(R low, R high) noexcept {
        if (low < R{1} / k_band_large<R> || high > k_band_large<R>) {
            return band_root(low) * band_root(high);
        }
        return band_root(low * high);
    }

    /// The power of two whose square is the first past R's largest number.
    template <typename R>
    inline constexpr R k_band_root_of_range = static_cast<R>(std::is_same<R, float>::value ? 0x1p64 : 0x1p512);

    /// The outer edge of an end band, as far from its centre in ratio as the inner edge is; infinity
    /// where R does not hold it, which no list has for an edge. Nothing here passes R, so a refusal is
    /// a constant expression: `inner` is the mean of the centre and its neighbour, so the ratio
    /// passes R only where both it and the centre are past `k_band_root_of_range`, and the product is
    /// first formed over that number's square, a power of two.
    template <typename R>
    constexpr R band_outer_edge(R centre, R inner) noexcept {
        constexpr R root     = k_band_root_of_range<R>;
        constexpr R infinity = std::numeric_limits<R>::infinity();
        if (centre > root && centre / root > inner) {
            return infinity;
        }
        const R ratio = centre / inner;
        if ((centre >= root || ratio >= root)
            && (centre / root) * (ratio / root) > std::numeric_limits<R>::max() / root / root) {
            return infinity;
        }
        return centre * ratio;
    }

    // --- The standard's centres and labels ------------------------------------------------------

    /// How many third-octave bands have a label here: band m = 0 is 1 Hz and band 50 is 100 kHz.
    inline constexpr std::size_t k_labels = 51;

    /// 10^(m/10) for m = 0 to 50, IEC 61260-1's exact centres from 1 Hz (its 5.4, 1000 Hz times
    /// 10^(3x/10b)), twenty-two digits of each: the ten of a decade are the ten of every decade. In
    /// `double` each is the nearest one, and in `float` that double's cast, the nearest `float`.
    /// Eighteen digits would not do: 10^(2/10) stands a hundredth of a last place from the middle of
    /// two doubles.
    // clang-format off
    template <typename T>
    inline constexpr std::array<T, k_labels> k_tenth_decades = {
        static_cast<T>(1.0), static_cast<T>(1.258925411794167210424),
        static_cast<T>(1.584893192461113485202), static_cast<T>(1.995262314968879601352),
        static_cast<T>(2.511886431509580111085), static_cast<T>(3.162277660168379331999),
        static_cast<T>(3.981071705534972507703), static_cast<T>(5.011872336272722850016),
        static_cast<T>(6.309573444801932494344), static_cast<T>(7.943282347242815020659),
        static_cast<T>(10.0), static_cast<T>(12.58925411794167210424),
        static_cast<T>(15.84893192461113485202), static_cast<T>(19.95262314968879601352),
        static_cast<T>(25.11886431509580111085), static_cast<T>(31.62277660168379331999),
        static_cast<T>(39.81071705534972507703), static_cast<T>(50.11872336272722850016),
        static_cast<T>(63.09573444801932494344), static_cast<T>(79.43282347242815020659),
        static_cast<T>(100.0), static_cast<T>(125.8925411794167210424),
        static_cast<T>(158.4893192461113485202), static_cast<T>(199.5262314968879601352),
        static_cast<T>(251.1886431509580111085), static_cast<T>(316.2277660168379331999),
        static_cast<T>(398.1071705534972507703), static_cast<T>(501.1872336272722850016),
        static_cast<T>(630.9573444801932494344), static_cast<T>(794.3282347242815020659),
        static_cast<T>(1000.0), static_cast<T>(1258.925411794167210424),
        static_cast<T>(1584.893192461113485202), static_cast<T>(1995.262314968879601352),
        static_cast<T>(2511.886431509580111085), static_cast<T>(3162.277660168379331999),
        static_cast<T>(3981.071705534972507703), static_cast<T>(5011.872336272722850016),
        static_cast<T>(6309.573444801932494344), static_cast<T>(7943.282347242815020659),
        static_cast<T>(10000.0), static_cast<T>(12589.25411794167210424),
        static_cast<T>(15848.93192461113485202), static_cast<T>(19952.62314968879601352),
        static_cast<T>(25118.86431509580111085), static_cast<T>(31622.77660168379331999),
        static_cast<T>(39810.71705534972507703), static_cast<T>(50118.72336272722850016),
        static_cast<T>(63095.73444801932494344), static_cast<T>(79432.82347242815020659),
        static_cast<T>(100000.0)};
    // clang-format on

    /// The labels of a decade, in hundredths: ISO 266:1997's preferred frequencies (its table 1),
    /// which its 4.2 extends by powers of ten.
    inline constexpr std::array<std::int32_t, 10> k_label_hundredths = {100, 125, 160, 200, 250,
                                                                        315, 400, 500, 630, 800};

    /// The label of band m, the R nearest its decimal: an integer, or one over 10 or 100.
    template <typename R>
    constexpr R band_label(std::size_t m) noexcept {
        std::int32_t value = k_label_hundredths[m % 10];
        if (m < 10) {
            return static_cast<R>(value) / R{100};
        }
        if (m < 20) {
            return static_cast<R>(value) / R{10};
        }
        for (std::size_t decade = 2; decade < m / 10; ++decade) {
            value *= 10;
        }
        return static_cast<R>(value);
    }

    /// The band whose label is exactly x; `k_labels` where x is none's.
    template <typename R>
    constexpr std::size_t band_of_label(R x) noexcept {
        for (std::size_t m = 0; m < k_labels; ++m) {
            const R label = band_label<R>(m);
            if (x >= label && x <= label) {
                return m;
            }
        }
        return k_labels;
    }

    // --- Edges, and what makes a list -----------------------------------------------------------

    /// The N + 1 edges of N ascending centres, N at least 2: between two centres their geometric
    /// mean, and at each end an outer edge as far from its centre, in ratio, as the inner one.
    template <typename R, std::size_t N>
    constexpr std::array<R, N + 1> band_edges_of(const std::array<R, N>& centre) noexcept {
        std::array<R, N + 1> edge{};
        for (std::size_t b = 1; b < N; ++b) {
            edge[b] = band_mean(centre[b - 1], centre[b]);
        }
        edge[0] = band_outer_edge(centre[0], edge[1]);
        edge[N] = band_outer_edge(centre[N - 1], edge[N - 1]);
        return edge;
    }

    /// Whether these are centres: numbers above 0, ascending, each strictly between its band's two
    /// edges as R holds them, so a band has a width and a crossover is between its two centres.
    template <typename R, std::size_t N>
    constexpr bool are_band_centres(const std::array<R, N>& centre) noexcept {
        for (std::size_t b = 0; b < N; ++b) {
            if (!is_band_number(centre[b]) || (b > 0 && !(centre[b - 1] < centre[b]))) {
                return false;
            }
        }
        if constexpr (N >= 2) {
            const std::array<R, N + 1> edge = band_edges_of(centre);
            for (std::size_t b = 0; b < N; ++b) {
                if (!is_band_number(edge[b]) || !is_band_number(edge[b + 1]) || !(edge[b] < centre[b])
                    || !(centre[b] < edge[b + 1])) {
                    return false;
                }
            }
        }
        return true;
    }

    /// The list of these centres, each band's Q its centre over the width between its edges.
    template <typename R, std::size_t N>
    constexpr bands<R, N> bands_of(const std::array<R, N>& centre) noexcept {
        const std::array<R, N + 1> edge = band_edges_of(centre);
        bands<R, N>                list{centre, {}};
        for (std::size_t b = 0; b < N; ++b) {
            list.q[b] = centre[b] / (edge[b + 1] - edge[b]);
        }
        return list;
    }

    /// A rate in R; 0, which is no rate, where it is not finite, not above 0 or past R's largest.
    template <typename R, typename Rate>
    constexpr R band_rate(Rate rate) noexcept {
        if constexpr (std::is_floating_point<Rate>::value) {
            using wide = std::common_type_t<R, Rate>;
            if (!(rate > Rate{0}) || !(static_cast<wide>(rate) <= static_cast<wide>(std::numeric_limits<R>::max()))) {
                return R{0};
            }
        }
        return static_cast<R>(rate);
    }

} // namespace detail


/// The exact base-10 centres of IEC 61260-1 between two nominal labels, in hertz, each the number
/// of R nearest it: of N third-octave bands where the labels are N - 1 third-octaves apart, and of N
/// octave bands where they are N - 1 octaves apart and name octave bands. Each Q is the spacing's.
/// `invalid_argument` where an end is not exactly a label from 1 Hz to 100 kHz, where the labels are
/// neither, and where they do not ascend. The type of the first end is the list's.
template <std::size_t N, typename R>
constexpr expected<bands<R, N>, status> standard_bands(R low, typename detail::band_end<R>::type high) noexcept {
    static_assert(N >= 2, "catenae: standard_bands(): a series has two bands or more");
    const std::size_t first = detail::band_of_label(low);
    const std::size_t last  = detail::band_of_label(high);
    if (first >= detail::k_labels || last >= detail::k_labels || !(first < last)) {
        return unexpected(status::invalid_argument);
    }
    const bool are_thirds  = last - first == N - 1;
    const bool are_octaves = last - first == 3 * (N - 1) && first % 3 == 0;
    if (!are_thirds && !are_octaves) {
        return unexpected(status::invalid_argument);
    }
    std::array<R, N> centre{};
    for (std::size_t b = 0; b < N; ++b) {
        centre[b] = detail::k_tenth_decades<R>[first + (are_thirds ? b : 3 * b)];
    }
    return detail::bands_of(centre);
}


/// N centres in hertz spaced log-evenly from exactly `low` to exactly `high`: a centre between them
/// is the nearer end times or over a power of one ratio. Each Q is the spacing's.
/// `invalid_argument` where an end is not finite or not above 0, where they do not ascend, and where
/// they stand so near that R does not hold each centre between its band's two edges, or so far that it
/// does not hold their ratio or an outer edge. The type of the first end is the list's.
template <std::size_t N, typename R>
constexpr expected<bands<R, N>, status> spaced_bands(R low, typename detail::band_end<R>::type high) noexcept {
    static_assert(N >= 2, "catenae: spaced_bands(): two bands or more");
    if (!detail::is_band_number(low) || !detail::is_band_number(high) || !(low < high)) {
        return unexpected(status::invalid_argument);
    }
    if (low < R{1} && high > low * std::numeric_limits<R>::max()) {
        return unexpected(status::invalid_argument);
    }
    const R          ratio = detail::band_nth_root(high / low, N - 1);
    std::array<R, N> centre{};
    for (std::size_t b = 0; b < N; ++b) {
        centre[b] = 2 * b < N ? low * detail::band_power(ratio, b) : high / detail::band_power(ratio, N - 1 - b);
    }
    if (!detail::are_band_centres(centre)) {
        return unexpected(status::invalid_argument);
    }
    return detail::bands_of(centre);
}


/// The caller's own centres, two or more, in hertz, each Q the spacing's. `invalid_argument` where
/// one is not finite or not above 0, where they do not ascend, and where two stand so near that R does
/// not hold each centre between its band's two edges, or so far apart that it does not hold an outer
/// edge.
template <typename R, std::size_t N>
constexpr expected<bands<R, N>, status> explicit_bands(const std::array<R, N>& centres) noexcept {
    static_assert(N >= 2, "catenae: explicit_bands(centres): two bands or more; one band is given its Q");
    if (!detail::are_band_centres(centres)) {
        return unexpected(status::invalid_argument);
    }
    return detail::bands_of(centres);
}


/// The caller's own centres, one or more, in hertz, and a Q for each. `invalid_argument` where
/// `explicit_bands(centres)` gives it, and where a Q is not finite or not above 0.
template <typename R, std::size_t N>
constexpr expected<bands<R, N>, status> explicit_bands(const std::array<R, N>& centres,
                                                       const std::array<R, N>& qs) noexcept {
    if (!detail::are_band_centres(centres)) {
        return unexpected(status::invalid_argument);
    }
    for (std::size_t b = 0; b < N; ++b) {
        if (!detail::is_band_number(qs[b])) {
            return unexpected(status::invalid_argument);
        }
    }
    return bands<R, N>{centres, qs};
}


/// The N - 1 frequencies a crossover of the list's N bands divides at, in the list's own unit: the
/// geometric mean of each two neighbouring centres. The Qs are not read.
template <typename R, std::size_t N, band_unit Unit>
constexpr std::array<R, N - 1> crossover_frequencies(const band_list<R, N, Unit>& list) noexcept {
    static_assert(N >= 2, "catenae: crossover_frequencies(): two bands or more");
    std::array<R, N - 1> between{};
    for (std::size_t b = 0; b + 1 < N; ++b) {
        between[b] = detail::band_mean(list.centre[b], list.centre[b + 1]);
    }
    return between;
}


/// The N + 1 edges of the list's bands, in the list's own unit: `crossover_frequencies(list)`, and at
/// each end an outer edge as far from its centre, in ratio, as the inner one. The Qs are not read.
template <typename R, std::size_t N, band_unit Unit>
constexpr std::array<R, N + 1> band_edges(const band_list<R, N, Unit>& list) noexcept {
    static_assert(N >= 2, "catenae: band_edges(): two bands or more");
    return detail::band_edges_of(list.centre);
}


/// A list in hertz as cycles per sample at `rate`, for a stage in the format S: each centre
/// `cycles_per_sample(centre, rate)`, one division, and each Q as it was. The list is in `float` for
/// `float` and the fixed-point formats and in `double` for `double`; the rate is a number of hertz of
/// any arithmetic type. `invalid_argument` where the rate is not finite or not above 0, and where two
/// centres stood so near that the quotients, rounded, are no list `explicit_bands()` would make; and
/// `out_of_range` where a centre is below `svf_min_frequency<S>` or above `svf_max_frequency<S>`, the
/// corners a section in S is designed within: at Nyquist, past it, or below the format's lowest.
template <typename S, typename R, std::size_t N, band_unit Unit, typename Rate>
constexpr expected<normalized_bands<R, N>, status> at_rate(const band_list<R, N, Unit>& list, Rate rate) noexcept {
    static_assert(Unit == band_unit::hertz,
                  "catenae: at_rate(): this list is in cycles per sample already; at_rate() takes one in hertz");
    static_assert(std::is_same<R, typename svf_spec<S>::real>::value,
                  "catenae: at_rate(): the list is in float for a stage in float or fixed point, in double for double");
    static_assert(std::is_arithmetic<Rate>::value,
                  "catenae: at_rate(): the rate is a number of hertz, of any arithmetic type");
    const R hertz = detail::band_rate<R>(rate);
    if (!detail::is_band_number(hertz)) {
        return unexpected(status::invalid_argument);
    }
    normalized_bands<R, N> out{{}, list.q};
    for (std::size_t b = 0; b < N; ++b) {
        // A centre past the rate is out of range whatever its quotient, which a small rate could
        // take past R's largest number.
        if (!(list.centre[b] <= hertz)) {
            return unexpected(status::out_of_range);
        }
        const R frequency = cycles_per_sample(list.centre[b], hertz);
        if (!(frequency >= svf_min_frequency<S>) || !(frequency <= svf_max_frequency<S>)) {
            return unexpected(status::out_of_range);
        }
        out.centre[b] = frequency;
    }
    if (!detail::are_band_centres(out.centre)) {
        return unexpected(status::invalid_argument);
    }
    return out;
}


CATENAE_END_NAMESPACE

#endif // CATENAE_BANDS_H
