// Copyright 2026 Timothy Place

/// @file bands.h
/// @brief Band centres: a list of N centres, each band with a Q, and its makers. Numbers only; no
/// stage (the design's MB9, MB10 and MB21).
///
/// Throwaway (docs/sketches/multiband). One list means "N bands from A to B" for the crossover, the
/// filter bank, the RTA and the graphic EQ: N centres, ascending. A crossover splits at the N - 1
/// geometric means of neighbouring centres; a bank puts a band-pass at each centre.
///
/// The list. `bands<R, N>` holds hertz, in `float` or `double`: the standard's centres are numbers
/// of hertz whatever the rate, the maintainer's own example is in hertz, and one constant list in
/// ROM serves every rate. A design holds cycles per sample, so `at_rate<S>(list, rate)` gives the
/// same list in that unit, `normalized_bands<R, N>`, a type of its own so the two units cannot be
/// passed for one another, and refuses a centre the format S cannot be designed at. Each band has a
/// Q beside its centre, two arrays and not an array of pairs, so that a crossover, which reads the
/// centres alone, takes `list.centre` as it is. A maker sets each Q to the spacing's own, the
/// centre over the width between the geometric means with its neighbours (1.42 for an octave
/// series, 4.33 for a third-octave one); `with_q()` sets another, for a vocoder's band of Q 20
/// whose spacing is a third of an octave. `N` is the type's.
///
/// The makers are `constexpr` and work in R alone, calling no maths library: a list that is a
/// constant is in ROM and costs nothing at run time, and one made at run time in `float` runs no
/// operation in `double`, so an image for a core with a single-precision unit links no software
/// double either way. C++17 has no `constexpr` `pow`, so the standard maker reads its centres from a
/// table of 10^(m/10) for m = 0 to 50 (seam_tables.h, each entry rounded once from the exact value,
/// in `float` and in `double`), and the plain maker takes the ratio's root by Newton's iteration
/// and the geometric means a square root the same way, each within a few of R's last bits
/// (seam/README.md has what was measured).
///
/// | Maker                               |                                                                  |
/// |-------------------------------------|------------------------------------------------------------------|
/// | `standard_bands<N>(low, high)`      | the exact IEC 61260-1 base-10 centres between two nominal ends   |
/// | `spaced_bands<N>(low, high)`        | N centres log-evenly through exactly the two numbers given       |
/// | `explicit_bands(centres[, q])`      | the caller's own, ascending                                      |
/// | `band_edges(list)`                  | N + 1 edges: the geometric means, the two ends mirrored          |
/// | `crossover_frequencies(list)`       | the N - 1 geometric means of neighbouring centres                |
/// | `at_rate<S>(list, rate)`            | hertz to cycles per sample, within S's designer's bounds         |
///
/// `standard_bands<10>(31.5, 16000.0)` is the ten octave centres of a graphic EQ and
/// `standard_bands<31>(20.0, 20000.0)` the 31 third-octave ones. The nominal ends are the labels
/// the standard prints (31.5 for the band whose exact centre is 31.62 Hz). A count and ends that
/// are no octave or third-octave series are refused: an end that is no label from 1 Hz to 100 kHz,
/// or labels that are not N - 1 third-octaves apart, nor N - 1 octaves apart on the octave series.

#ifndef SKETCH_BANDS_H
#define SKETCH_BANDS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/expected.h"
#include "catenae/frequency.h"
#include "catenae/svf_design.h"
#include "sketch/seam_tables.h"

namespace sketch {


    /// The unit a list's centres are in.
    enum class band_unit : std::uint8_t {
        hertz,             ///< what a maker gives
        cycles_per_sample, ///< what a design is made from
    };


    /// N band centres, ascending, each with its Q, in `float` or `double`. An aggregate: a maker gives
    /// one checked, and one written by hand is its author's.
    template <typename R, std::size_t N, band_unit Unit>
    struct band_list {
        static_assert(std::is_same<R, float>::value || std::is_same<R, double>::value,
                      "sketch: a band list is in float or double");
        static_assert(N >= 1, "sketch: a band list has a band or more");

        using real                        = R;    ///< the type its numbers are in
        static constexpr std::size_t size = N;    ///< how many bands
        static constexpr band_unit   unit = Unit; ///< what its centres count

        std::array<R, N> centre; ///< each band's centre, ascending
        std::array<R, N> q;      ///< each band's centre over its width

        /// A copy with this Q in every band.
        constexpr band_list with_q(R value) const noexcept {
            band_list copy = *this;
            for (std::size_t i = 0; i < N; ++i) {
                copy.q[i] = value;
            }
            return copy;
        }

        /// A copy with this Q in band `band`.
        constexpr band_list with_q(std::size_t band, R value) const noexcept {
            band_list copy = *this;
            copy.q[band]   = value;
            return copy;
        }
    };

    /// A list in hertz: what the makers give.
    template <typename R, std::size_t N>
    using bands = band_list<R, N, band_unit::hertz>;

    /// A list in cycles per sample: what `at_rate()` gives and a designer takes.
    template <typename R, std::size_t N>
    using normalized_bands = band_list<R, N, band_unit::cycles_per_sample>;


    namespace detail {

        /// T, where it must not take part in deduction.
        template <typename T>
        struct same_type {
            using type = T;
        };
        template <typename T>
        using same = typename same_type<T>::type;

        /// Whether x is finite: false for a NaN or an infinity.
        template <typename R>
        constexpr bool band_finite(R x) noexcept {
            return x <= std::numeric_limits<R>::max() && x >= -std::numeric_limits<R>::max();
        }

        /// The square root of x above 0, by Newton's iteration from above, which falls until it is
        /// within R's last bits of the root; 0 for anything else.
        template <typename R>
        constexpr R band_root(R x) noexcept {
            if (!(x > R{0}) || !band_finite(x)) {
                return R{0};
            }
            R y = x > R{1} ? x : R{1};
            for (int i = 0; i < 256; ++i) {
                const R next = (y + x / y) / R{2};
                if (!(next < y)) {
                    break;
                }
                y = next;
            }
            return y;
        }

        /// r to the power n, by squaring.
        template <typename R>
        constexpr R band_power(R r, std::size_t n) noexcept {
            R out = R{1};
            R sq  = r;
            while (n != 0) {
                if ((n & 1u) != 0) {
                    out *= sq;
                }
                n >>= 1u;
                if (n != 0) {
                    sq *= sq;
                }
            }
            return out;
        }

        /// The n-th root of rho, 1 or above, by Newton's iteration from 1 + (rho - 1) / n, which is not
        /// below the root (Bernoulli's inequality) and falls to it.
        template <typename R>
        constexpr R band_nth_root(R rho, std::size_t n) noexcept {
            const R count = static_cast<R>(n);
            R       r     = R{1} + (rho - R{1}) / count;
            for (int i = 0; i < 8192; ++i) {
                const R next = ((count - R{1}) * r + rho / band_power(r, n - 1)) / count;
                if (!(next < r)) {
                    break;
                }
                r = next;
            }
            return r;
        }

        /// The nominal third-octave labels of a decade, in hundredths: 1, 1.25, 1.6, 2, 2.5, 3.15, 4,
        /// 5, 6.3 and 8, the same in every decade (31.5, 315, 3150). Recalled from the standard's table
        /// of nominal mid-band frequencies (IEC 61260-1, and ISO 266's preferred frequencies), not read
        /// from it for this sketch: the design's review reads them against the text. The octave labels
        /// are every third, from 1: 1, 2, 4, 8, 16, 31.5, 63, 125, 250, 500, 1000.
        inline constexpr std::array<std::int32_t, 10> k_nominal_hundredths = {100, 125, 160, 200, 250,
                                                                              315, 400, 500, 630, 800};

        /// How many third-octave bands the table holds: m = 0, 1 Hz, to m = 50, 100 kHz.
        inline constexpr std::size_t k_tenth_decades = 51;

        /// The nominal label of band m, whose exact centre is 10^(m/10) Hz: the R nearest the decimal.
        template <typename R>
        constexpr R band_nominal(std::size_t m) noexcept {
            std::int32_t      value  = k_nominal_hundredths[m % 10];
            const std::size_t decade = m / 10;
            if (decade >= 2) {
                for (std::size_t d = 2; d < decade; ++d) {
                    value *= 10;
                }
                return static_cast<R>(value);
            }
            return static_cast<R>(value) / (decade == 1 ? R{10} : R{100});
        }

        /// The exact centre of band m, 10^(m/10) Hz, the R nearest it.
        template <typename R>
        constexpr R band_exact(std::size_t m) noexcept {
            if constexpr (std::is_same<R, float>::value) {
                return k_tenth_decades_f32[m];
            }
            else {
                return k_tenth_decades_f64[m];
            }
        }

        /// The band whose nominal label x is; `k_tenth_decades` where it is none's. A label written
        /// in R, 6.3f or 31.5, is the label here to the bit, a quotient of two integers rounded once;
        /// four of R's last bits are allowed for one that was computed.
        template <typename R>
        constexpr std::size_t band_of_nominal(R x) noexcept {
            for (std::size_t m = 0; m < k_tenth_decades; ++m) {
                const R label = band_nominal<R>(m);
                const R off   = x > label ? x - label : label - x;
                if (off <= label * (R{4} * std::numeric_limits<R>::epsilon())) {
                    return m;
                }
            }
            return k_tenth_decades;
        }

        /// The N + 1 edges of N ascending centres, N at least 2: between two centres their geometric
        /// mean, and each end's outer edge as far from its centre, in ratio, as its inner one.
        template <typename R, std::size_t N>
        constexpr std::array<R, N + 1> band_edges_of(const std::array<R, N>& centre) noexcept {
            std::array<R, N + 1> edge{};
            for (std::size_t i = 1; i < N; ++i) {
                edge[i] = band_root(centre[i - 1] * centre[i]);
            }
            edge[0] = centre[0] * (centre[0] / edge[1]);
            edge[N] = centre[N - 1] * (centre[N - 1] / edge[N - 1]);
            return edge;
        }

        /// A list of these centres, each band's Q its centre over the width between its edges.
        template <typename R, std::size_t N>
        constexpr bands<R, N> band_list_of(const std::array<R, N>& centre) noexcept {
            const std::array<R, N + 1> edge = band_edges_of(centre);
            bands<R, N>                list{centre, {}};
            for (std::size_t i = 0; i < N; ++i) {
                list.q[i] = centre[i] / (edge[i + 1] - edge[i]);
            }
            return list;
        }

        /// The same as a maker returns it: `invalid_argument` where a centre is not finite or not above 0,
        /// where they do not ascend, or where two are so near that a band between them has no width in R.
        template <typename R, std::size_t N>
        constexpr catenae::expected<bands<R, N>, catenae::status>
        checked_list_of(const std::array<R, N>& centre) noexcept {
            for (std::size_t i = 0; i < N; ++i) {
                if (!band_finite(centre[i]) || !(centre[i] > R{0}) || (i > 0 && !(centre[i - 1] < centre[i]))) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            const std::array<R, N + 1> edge = band_edges_of(centre);
            for (std::size_t i = 0; i < N; ++i) {
                if (!band_finite(edge[i]) || !band_finite(edge[i + 1]) || !(edge[i] < edge[i + 1])) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            return band_list_of(centre);
        }

    } // namespace detail


    /// The exact IEC 61260-1 base-10 centres of the N bands between two nominal ends, in hertz: 1000
    /// times 10^(n/10) for a third-octave series, 1000 times 10^(3n/10) for an octave one, each the R
    /// nearest it. `standard_bands<10>(31.5, 16000.0)` is a graphic EQ's ten octave centres and
    /// `standard_bands<31>(20.0, 20000.0)` the 31 third-octave ones. `invalid_argument` where an end
    /// is no nominal label from 1 Hz to 100 kHz, or the two labels are not N - 1 third-octaves apart,
    /// nor N - 1 octaves apart with both on the octave series.
    template <std::size_t N, typename R>
    constexpr catenae::expected<bands<R, N>, catenae::status> standard_bands(R               nominal_low,
                                                                             detail::same<R> nominal_high) noexcept {
        static_assert(std::is_same<R, float>::value || std::is_same<R, double>::value,
                      "sketch: standard_bands(): the ends are float or double, 31.5 or 31.5f, the type of the list");
        static_assert(N >= 2, "sketch: standard_bands(): a series has two bands or more");
        const std::size_t low  = detail::band_of_nominal(nominal_low);
        const std::size_t high = detail::band_of_nominal(nominal_high);
        if (low >= detail::k_tenth_decades || high >= detail::k_tenth_decades || high <= low) {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
        const std::size_t span = high - low;
        std::size_t       step = 0;
        if (span == N - 1) {
            step = 1;
        }
        else if (span == 3 * (N - 1) && low % 3 == 0) {
            step = 3;
        }
        else {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
        std::array<R, N> centre{};
        for (std::size_t i = 0; i < N; ++i) {
            centre[i] = detail::band_exact<R>(low + step * i);
        }
        return detail::band_list_of(centre);
    }


    /// N centres spaced log-evenly through exactly the two numbers given, in hertz: the first is `low`
    /// and the last `high`, to the bit, and each between is the one before times the same ratio, within
    /// a few of R's last bits. `invalid_argument` where an end is not finite or not above 0, `low` is
    /// not below `high`, or R has no N centres that ascend between them, each band with a width.
    template <std::size_t N, typename R>
    constexpr catenae::expected<bands<R, N>, catenae::status> spaced_bands(R low, detail::same<R> high) noexcept {
        static_assert(std::is_same<R, float>::value || std::is_same<R, double>::value,
                      "sketch: spaced_bands(): the ends are float or double, 100.0 or 100.0f, the type of the list");
        static_assert(N >= 2, "sketch: spaced_bands(): two bands or more");
        if (!detail::band_finite(low) || !detail::band_finite(high) || !(low > R{0}) || !(low < high)) {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
        const R          ratio = detail::band_nth_root(high / low, N - 1);
        std::array<R, N> centre{};
        for (std::size_t i = 0; i < N; ++i) {
            // Each half from its own end, so the ends are the numbers given and an error grows from
            // each toward the middle only.
            centre[i] = 2 * i < N ? low * detail::band_power(ratio, i) : high / detail::band_power(ratio, N - 1 - i);
        }
        return detail::checked_list_of(centre);
    }


    /// The caller's own centres, two or more, in hertz, each band's Q its spacing's.
    /// `invalid_argument` where one is not finite or not above 0, they do not ascend, or two are so near
    /// that a band between them has no width in R.
    template <typename R, std::size_t N>
    constexpr catenae::expected<bands<R, N>, catenae::status> explicit_bands(const std::array<R, N>& centre) noexcept {
        static_assert(N >= 2, "sketch: explicit_bands(centres): two bands or more; one band is given its Q");
        return detail::checked_list_of(centre);
    }


    /// The caller's own centres, in hertz, and each band's own Q. `invalid_argument` where a number is
    /// not finite or not above 0, or the centres do not ascend.
    template <typename R, std::size_t N>
    constexpr catenae::expected<bands<R, N>, catenae::status> explicit_bands(const std::array<R, N>& centre,
                                                                             const std::array<R, N>& q) noexcept {
        for (std::size_t i = 0; i < N; ++i) {
            if (!detail::band_finite(centre[i]) || !(centre[i] > R{0}) || (i > 0 && !(centre[i - 1] < centre[i]))
                || !detail::band_finite(q[i]) || !(q[i] > R{0})) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
        }
        return bands<R, N>{centre, q};
    }


    /// A list's N + 1 band edges, in its own unit: the geometric mean of each two neighbouring
    /// centres, and at each end an outer edge as far from the centre, in ratio, as the inner one.
    template <typename R, std::size_t N, band_unit Unit>
    constexpr std::array<R, N + 1> band_edges(const band_list<R, N, Unit>& list) noexcept {
        static_assert(N >= 2, "sketch: band_edges(): two bands or more");
        return detail::band_edges_of(list.centre);
    }


    /// The N - 1 frequencies a crossover of the list's N bands splits at, in the list's own unit: the
    /// geometric means of neighbouring centres. A list's Qs are not read.
    template <typename R, std::size_t N, band_unit Unit>
    constexpr std::array<R, N - 1> crossover_frequencies(const band_list<R, N, Unit>& list) noexcept {
        static_assert(N >= 2, "sketch: crossover_frequencies(): two bands or more");
        std::array<R, N - 1> out{};
        for (std::size_t i = 0; i + 1 < N; ++i) {
            out[i] = detail::band_root(list.centre[i] * list.centre[i + 1]);
        }
        return out;
    }


    /// A list in hertz as cycles per sample at `rate`, a number of hertz of any arithmetic type, for a
    /// stage in the format S: each centre one division, `catenae::cycles_per_sample`, and each Q as it
    /// was. `invalid_argument` where the rate is not finite or not above 0; `out_of_range` where a
    /// centre is below `catenae::svf_min_frequency<S>` or above `catenae::svf_max_frequency<S>`, the
    /// bounds S's sections are designed within, so at Nyquist or past it, or below the format's lowest.
    template <typename S, std::size_t N, typename Rate>
    constexpr catenae::expected<normalized_bands<typename catenae::svf_spec<S>::real, N>, catenae::status>
    at_rate(const bands<typename catenae::svf_spec<S>::real, N>& list, Rate rate) noexcept {
        using real = typename catenae::svf_spec<S>::real;
        static_assert(std::is_arithmetic<Rate>::value, "sketch: at_rate(): the rate is a number of hertz");
        const real hertz = static_cast<real>(rate);
        if (!detail::band_finite(hertz) || !(hertz > real{0})) {
            return catenae::unexpected(catenae::status::invalid_argument);
        }
        normalized_bands<real, N> out{{}, list.q};
        for (std::size_t i = 0; i < N; ++i) {
            const real f = catenae::cycles_per_sample(list.centre[i], hertz);
            if (!(f >= catenae::svf_min_frequency<S>) || !(f <= catenae::svf_max_frequency<S>)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            out.centre[i] = f;
        }
        return out;
    }


} // namespace sketch

#endif // SKETCH_BANDS_H
